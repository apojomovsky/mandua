#include "mcp/export.h"

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <stdexcept>
#include <vector>

namespace mandua::mcp {
namespace {

// One end for this program and another for the one it starts.
class Pipe {
 public:
  Pipe() {
    if (pipe2(ends_.data(), O_CLOEXEC) != 0) {
      throw std::runtime_error("Cannot start the export");
    }
  }
  ~Pipe() {
    close(ends_[0]);
    if (ends_[1] >= 0) close(ends_[1]);
  }
  Pipe(const Pipe&) = delete;
  Pipe& operator=(const Pipe&) = delete;

  int Out() const { return ends_[0]; }
  int In() const { return ends_[1]; }
  void CloseIn() {
    close(ends_[1]);
    ends_[1] = -1;
  }

 private:
  std::array<int, 2> ends_ = {-1, -1};
};

}  // namespace

Pdf Export(const std::filesystem::path& program,
           const std::filesystem::path& root, const std::string& id,
           const std::string& profile) {
  Pipe document;
  Pipe messages;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  // What clients send is not for it.
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null",
                                   O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, document.In(), STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&actions, messages.In(), STDERR_FILENO);
  std::vector<std::string> words = {program.string(), "--notes", root.string(),
                                    id, "-"};
  if (!profile.empty()) words.insert(words.end(), {"--for", profile});
  std::vector<char*> raw;
  for (auto& word : words) raw.push_back(word.data());
  raw.push_back(nullptr);
  pid_t child = 0;
  const int started = posix_spawn(&child, words[0].c_str(), &actions, nullptr,
                                  raw.data(), environ);
  posix_spawn_file_actions_destroy(&actions);
  if (started != 0) {
    throw std::runtime_error("Exporting is not installed here");
  }
  document.CloseIn();
  messages.CloseIn();
  Pdf result;
  std::array<pollfd, 2> ends = {
      {{document.Out(), POLLIN, 0}, {messages.Out(), POLLIN, 0}}};
  const std::array texts = {&result.bytes, &result.problems};
  std::array<char, 65536> buffer{};
  while (ends[0].fd >= 0 || ends[1].fd >= 0) {
    if (poll(ends.data(), ends.size(), -1) < 0 && errno != EINTR) break;
    for (std::size_t i = 0; i < ends.size(); ++i) {
      if (ends[i].fd < 0 || ends[i].revents == 0) continue;
      const auto size = read(ends[i].fd, buffer.data(), buffer.size());
      if (size > 0) {
        texts[i]->append(buffer.data(), static_cast<std::size_t>(size));
      } else if (size == 0 || errno != EINTR) {
        ends[i].fd = -1;
      }
    }
  }
  int status = 0;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
  }
  if (!result.problems.empty() && result.problems.back() == '\n') {
    result.problems.pop_back();
  }
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    constexpr std::string_view name = "mandua: ";
    if (result.problems.starts_with(name)) {
      result.problems.erase(0, name.size());
    }
    throw std::runtime_error(result.problems.empty() ? "The export failed"
                                                     : result.problems);
  }
  return result;
}

}  // namespace mandua::mcp
