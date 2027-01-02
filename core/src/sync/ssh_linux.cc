#include "sync/ssh_run.h"

#if defined(__linux__) && !defined(__ANDROID__)

#include <fcntl.h>
#include <poll.h>
#include <sodium.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <utility>

#include "mandua/language.h"
#include "mandua/places.h"

#include "sync/crypto.h"

namespace mandua::sync {

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// With nothing going either way for so long, nobody is there any more. Nothing
// that is asked for takes as much.
constexpr auto kLongestSilence = std::chrono::seconds(90);
// What is kept of what the other computer says.
constexpr std::size_t kMostOutput = std::size_t{1} << 20U;

class File {
 public:
  explicit File(int number = -1) : number_(number) {}
  ~File() { Close(); }
  File(File&& other) noexcept : number_(std::exchange(other.number_, -1)) {}
  File& operator=(File&& other) noexcept {
    std::swap(number_, other.number_);
    return *this;
  }
  [[nodiscard]] int Get() const { return number_; }
  void Close() {
    if (number_ >= 0) close(number_);
    number_ = -1;
  }

 private:
  int number_;
};

[[noreturn]] void Fail() {
  throw std::runtime_error(Tr("Cannot start the program ssh of this computer"));
}

// Two ends; what is written in one is read from the other.
std::pair<File, File> Ends() {
  std::array<int, 2> ends = {};
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends.data()) != 0) {
    Fail();
  }
  return {File(ends[0]), File(ends[1])};
}

// Gives ssh the password when it asks. It waits in a pipe that has a name, so
// it is in no file, argument or environment.
class Waiting final : public Asked {
 public:
  explicit Waiting(const std::string& password) {
    const auto parent = CurrentPlaces().state / "asking";
    fs::create_directories(parent);
    folder_ = parent / Hex(RandomBytes(16));
    if (mkdir(folder_.c_str(), S_IRWXU) != 0) Fail();
    std::ofstream(Program()) << "#!/bin/sh\n"
                                "# Gives ssh what waits in a pipe.\n"
                                "IFS= read -r answer <\"$MANDUA_ANSWER\"\n"
                                "printf '%s\\n' \"$answer\"\n";
    fs::permissions(Program(), fs::perms::owner_all);
    if (mkfifo(Answer().c_str(), S_IRUSR | S_IWUSR) != 0) Fail();
    pipe_ = File(open(Answer().c_str(), O_RDWR | O_CLOEXEC | O_NONBLOCK));
    // Some ask in two ways. Whoever asks more often gets nothing, and does not
    // wait for ever.
    std::string text = password + '\n' + password + "\n\n\n\n\n\n\n";
    const auto size = static_cast<ssize_t>(text.size());
    const bool whole = pipe_.Get() >= 0 &&
                       write(pipe_.Get(), text.data(), text.size()) == size;
    sodium_memzero(text.data(), text.size());
    if (!whole) Fail();
  }
  ~Waiting() override {
    std::error_code ignored;
    fs::remove_all(folder_, ignored);
  }

  [[nodiscard]] std::vector<std::string> Environment() const override {
    return {"SSH_ASKPASS=" + Program().string(),
            "MANDUA_ANSWER=" + Answer().string()};
  }

 private:
  [[nodiscard]] fs::path Program() const { return folder_ / "answer"; }
  [[nodiscard]] fs::path Answer() const { return folder_ / "pipe"; }

  fs::path folder_;
  File pipe_;
};

// Programs that start in their own group, so that all of it can be ended.
pid_t Spawn(const std::vector<std::string>& words,
            const std::vector<std::string>& environment, int input, int output,
            int error) {
  const auto pointers = [](const std::vector<std::string>& texts) {
    std::vector<char*> list;
    // The system does not change them.
    for (const auto& text : texts) {
      list.push_back(const_cast<char*>(text.c_str()));
    }
    list.push_back(nullptr);
    return list;
  };
  posix_spawn_file_actions_t files;
  posix_spawn_file_actions_init(&files);
  posix_spawn_file_actions_adddup2(&files, input, STDIN_FILENO);
  posix_spawn_file_actions_adddup2(&files, output, STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&files, error, STDERR_FILENO);
  posix_spawnattr_t how;
  posix_spawnattr_init(&how);
  sigset_t signals;
  sigemptyset(&signals);
  sigaddset(&signals, SIGPIPE);
  posix_spawnattr_setsigdefault(&how, &signals);
  // Without a terminal where it could ask.
  posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGDEF);
  pid_t child = -1;
  const int failed =
      posix_spawnp(&child, words[0].c_str(), &files, &how,
                   pointers(words).data(), pointers(environment).data());
  posix_spawnattr_destroy(&how);
  posix_spawn_file_actions_destroy(&files);
  if (failed != 0) {
    throw std::runtime_error(
        Tr("This computer does not have the program ssh. Install the package "
           "openssh-client, or openssh-clients in Fedora"));
  }
  return child;
}

std::vector<std::string> EnvironmentWith(
    const std::vector<std::string>& added) {
  std::vector<std::string> all;
  for (char** each = environ; *each != nullptr; ++each) {
    const std::string text = *each;
    if (!text.starts_with("SSH_ASKPASS") && !text.starts_with("LC_ALL=")) {
      all.push_back(text);
    }
  }
  all.insert(all.end(), added.begin(), added.end());
  return all;
}

}  // namespace

bool HasSsh() {
  return true;
}

std::unique_ptr<Asked> Keep(const std::string& password) {
  return std::make_unique<Waiting>(password);
}

std::optional<int> RunSsh(const std::vector<std::string>& words,
                          const std::vector<std::string>& added,
                          std::istream& input,
                          const std::function<void(std::uintmax_t)>& sent,
                          const std::atomic<bool>& cancelled,
                          Ssh::Answer& answer) {
  auto [in, its_in] = Ends();
  auto [out, its_out] = Ends();
  auto [errors, its_errors] = Ends();
  const pid_t child = Spawn(words, EnvironmentWith(added), its_in.Get(),
                            its_out.Get(), its_errors.Get());
  its_in.Close();
  its_out.Close();
  its_errors.Close();

  std::array<char, 65536> buffer = {};
  std::string_view left;
  std::uintmax_t total = 0;
  auto last = Clock::now();
  bool ended = false;
  const auto read_from = [&](File& file, std::string& text) {
    if (file.Get() < 0) return;
    std::array<char, 4096> piece = {};
    const auto got = recv(file.Get(), piece.data(), piece.size(), MSG_DONTWAIT);
    if (got > 0 && text.size() < kMostOutput) {
      text.append(piece.data(), static_cast<std::size_t>(got));
    } else if (got == 0 || (got < 0 && errno != EAGAIN && errno != EINTR)) {
      file.Close();
    }
    last = Clock::now();
  };
  while (out.Get() >= 0 || errors.Get() >= 0) {
    if (cancelled || Clock::now() - last > kLongestSilence) {
      ended = true;
      break;
    }
    if (left.empty() && in.Get() >= 0) {
      input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
      left = {buffer.data(), static_cast<std::size_t>(input.gcount())};
      if (left.empty()) in.Close();
    }
    // Those that are closed are skipped.
    std::array<pollfd, 3> files = {{{in.Get(), POLLOUT, 0},
                                    {out.Get(), POLLIN, 0},
                                    {errors.Get(), POLLIN, 0}}};
    if (poll(files.data(), files.size(), 100) <= 0) continue;
    if (files[0].revents != 0 && in.Get() >= 0) {
      const auto went =
          send(in.Get(), left.data(), left.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
      if (went > 0) {
        left.remove_prefix(static_cast<std::size_t>(went));
        total += static_cast<std::uintmax_t>(went);
        last = Clock::now();
        if (sent) sent(total);
      } else if (went < 0 && errno != EAGAIN && errno != EINTR) {
        // It ended without reading all. How it ended tells why.
        left = {};
        in.Close();
        input.setstate(std::ios::eofbit | std::ios::failbit);
      }
    }
    if (files[1].revents != 0) read_from(out, answer.output);
    if (files[2].revents != 0) read_from(errors, answer.error);
  }
  if (ended) kill(-child, SIGKILL);
  int status = 0;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
  }
  if (ended || !WIFEXITED(status)) return std::nullopt;
  return WEXITSTATUS(status);
}

}  // namespace mandua::sync

#endif
