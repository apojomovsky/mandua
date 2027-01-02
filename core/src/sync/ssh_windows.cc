#include "sync/ssh_run.h"

#ifdef _WIN32

#include <windows.h>
// After the one above, which it needs.
#include <sddl.h>
#include <sodium.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <thread>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// As on Linux.
constexpr auto kLongestSilence = std::chrono::seconds(90);
constexpr std::size_t kMostOutput = std::size_t{1} << 20U;
constexpr DWORD kLook = 100;

[[noreturn]] void Fail() {
  throw std::runtime_error(Tr("Cannot start the program ssh of this computer"));
}

class Handle {
 public:
  explicit Handle(HANDLE handle = nullptr) : handle_(handle) {}
  ~Handle() { Close(); }
  Handle(Handle&& other) noexcept
      : handle_(std::exchange(other.handle_, nullptr)) {}
  Handle& operator=(Handle&& other) noexcept {
    std::swap(handle_, other.handle_);
    return *this;
  }
  [[nodiscard]] HANDLE Get() const { return handle_; }
  [[nodiscard]] bool Is() const {
    return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
  }
  void Close() {
    if (Is()) CloseHandle(handle_);
    handle_ = nullptr;
  }

 private:
  HANDLE handle_;
};

std::wstring Wide(const std::string& text) {
  return PathFromUtf8(text).wstring();
}

// Beside the app.
fs::path Beside(const wchar_t* name) {
  std::wstring path(32768, L'\0');
  path.resize(GetModuleFileNameW(nullptr, path.data(),
                                 static_cast<DWORD>(path.size())));
  return fs::path(path).parent_path() / name;
}

// That of Windows, and not another one that is found before.
fs::path SystemSsh() {
  std::wstring path(MAX_PATH, L'\0');
  path.resize(GetSystemDirectoryW(path.data(), static_cast<UINT>(path.size())));
  return fs::path(path) / L"openssh" / "ssh.exe";
}

// Gives the password through a pipe that only this user can open.
class Waiting final : public Asked {
 public:
  explicit Waiting(std::string password)
      : name_(R"(\\.\pipe\mandua-)" + Hex(RandomBytes(16))),
        password_(std::move(password)) {
    SECURITY_ATTRIBUTES ours = {sizeof(ours), nullptr, FALSE};
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;GA;;;OW)", SDDL_REVISION_1, &ours.lpSecurityDescriptor,
            nullptr) == 0) {
      Fail();
    }
    pipe_ = Handle(CreateNamedPipeW(
        Wide(name_).c_str(),
        PIPE_ACCESS_OUTBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096,
        0, &ours));
    LocalFree(ours.lpSecurityDescriptor);
    if (!pipe_.Is()) Fail();
    giving_ = std::thread([this] {
      Give();
    });
  }
  ~Waiting() override {
    ending_ = true;
    // Whoever waits for a reader gets one. It may be busy with the last.
    while (!ended_) {
      const Handle reader(CreateFileW(Wide(name_).c_str(), GENERIC_READ, 0,
                                      nullptr, OPEN_EXISTING, 0, nullptr));
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    giving_.join();
    sodium_memzero(password_.data(), password_.size());
  }

  [[nodiscard]] std::vector<std::string> Environment() const override {
    return {"SSH_ASKPASS=" + Beside(L"mandua-answer.exe").string(),
            "MANDUA_ANSWER=" + name_};
  }

 private:
  void Give() {
    // Some ask in two ways. Whoever asks more often gets nothing.
    for (int times = 0; !ending_; ++times) {
      if (ConnectNamedPipe(pipe_.Get(), nullptr) == 0 &&
          GetLastError() != ERROR_PIPE_CONNECTED) {
        if (GetLastError() != ERROR_NO_DATA) break;
      } else if (!ending_) {
        std::string text = (times < 2 ? password_ : std::string()) + '\n';
        DWORD went = 0;
        WriteFile(pipe_.Get(), text.data(), static_cast<DWORD>(text.size()),
                  &went, nullptr);
        // Until it was read, or whoever asked ended.
        FlushFileBuffers(pipe_.Get());
        sodium_memzero(text.data(), text.size());
      }
      DisconnectNamedPipe(pipe_.Get());
    }
    ended_ = true;
  }

  const std::string name_;
  std::string password_;
  Handle pipe_;
  std::atomic<bool> ending_ = false;
  std::atomic<bool> ended_ = false;
  std::thread giving_;
};

// As programs take their arguments apart again.
std::wstring Line(const std::vector<std::string>& words) {
  std::wstring line;
  for (const auto& word : words) {
    if (!line.empty()) line += L' ';
    line += L'"';
    std::size_t slashes = 0;
    for (const wchar_t c : Wide(word)) {
      if (c == L'\\') {
        ++slashes;
        continue;
      }
      line.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
      slashes = 0;
      line += c;
    }
    line.append(2 * slashes, L'\\');
    line += L'"';
  }
  return line;
}

std::wstring EnvironmentWith(const std::vector<std::string>& added) {
  std::wstring all;
  const auto taken = [&added](std::wstring_view text) {
    return text.starts_with(L"SSH_ASKPASS") ||
           std::any_of(added.begin(), added.end(), [&](const auto& each) {
             return text.starts_with(Wide(each.substr(0, each.find('=') + 1)));
           });
  };
  wchar_t* const ours = GetEnvironmentStringsW();
  if (ours == nullptr) Fail();
  for (const wchar_t* each = ours; *each != L'\0';) {
    const std::wstring_view text(each);
    if (!taken(text)) all.append(text).push_back(L'\0');
    each += text.size() + 1;
  }
  FreeEnvironmentStringsW(ours);
  for (const auto& each : added) all.append(Wide(each)).push_back(L'\0');
  all.push_back(L'\0');
  return all;
}

// Two ends; the program gets the first one or the second.
std::pair<Handle, Handle> Ends(bool first_is_its) {
  SECURITY_ATTRIBUTES shared = {sizeof(shared), nullptr, TRUE};
  HANDLE read = nullptr;
  HANDLE write = nullptr;
  if (CreatePipe(&read, &write, &shared, 65536) == 0) Fail();
  SetHandleInformation(first_is_its ? write : read, HANDLE_FLAG_INHERIT, 0);
  return {Handle(read), Handle(write)};
}

struct Running {
  // Closing it ends the program and those that it started.
  Handle group;
  Handle program;
};

Running Launch(const fs::path& program, std::wstring line,
               std::wstring environment, std::array<HANDLE, 3> files) {
  Running running;
  running.group = Handle(CreateJobObjectW(nullptr, nullptr));
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (!running.group.Is() ||
      SetInformationJobObject(running.group.Get(),
                              JobObjectExtendedLimitInformation, &limits,
                              sizeof(limits)) == 0) {
    Fail();
  }
  // Only these, and not what something else opens meanwhile.
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<std::byte> room(size);
  STARTUPINFOEXW how = {};
  how.lpAttributeList =
      reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
  if (InitializeProcThreadAttributeList(how.lpAttributeList, 1, 0, &size) ==
      0) {
    Fail();
  }
  UpdateProcThreadAttribute(how.lpAttributeList, 0,
                            PROC_THREAD_ATTRIBUTE_HANDLE_LIST, files.data(),
                            sizeof(files), nullptr, nullptr);
  how.StartupInfo.cb = sizeof(how);
  how.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  how.StartupInfo.hStdInput = files[0];
  how.StartupInfo.hStdOutput = files[1];
  how.StartupInfo.hStdError = files[2];
  PROCESS_INFORMATION made = {};
  const BOOL began = CreateProcessW(
      program.c_str(), line.data(), nullptr, nullptr, TRUE,
      CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT |
          EXTENDED_STARTUPINFO_PRESENT,
      environment.data(), nullptr, &how.StartupInfo, &made);
  DeleteProcThreadAttributeList(how.lpAttributeList);
  if (began == 0) Fail();
  running.program = Handle(made.hProcess);
  const Handle thread(made.hThread);
  if (AssignProcessToJobObject(running.group.Get(), made.hProcess) == 0) {
    TerminateProcess(made.hProcess, 1);
    Fail();
  }
  ResumeThread(made.hThread);
  return running;
}

// The first that knows SSH_ASKPASS_REQUIRE is 8.4. One before would wait for
// somebody to type the password, where nobody can.
bool IsNewEnough() {
  const auto program = SystemSsh();
  std::error_code ignored;
  if (!fs::is_regular_file(program, ignored) ||
      !fs::is_regular_file(Beside(L"mandua-answer.exe"), ignored)) {
    return false;
  }
  try {
    std::istringstream nothing;
    const std::atomic<bool> never = false;
    Ssh::Answer answer;
    RunSsh({"ssh", "-V"}, {}, nothing, {}, never, answer);
    constexpr std::string_view name = "for_Windows_";
    const auto at = answer.error.find(name);
    if (at == std::string::npos) return false;
    int major = 0;
    int minor = 0;
    return std::sscanf(answer.error.c_str() + at + name.size(), "%d.%d", &major,
                       &minor) == 2 &&
           std::pair(major, minor) >= std::pair(8, 4);
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace

bool HasSsh() {
  static const bool has = IsNewEnough();
  return has;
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
  auto [its_in, in] = Ends(true);
  auto [out, its_out] = Ends(false);
  auto [errors, its_errors] = Ends(false);
  const auto program = words[0] == "ssh" ? SystemSsh() : PathFromUtf8(words[0]);
  auto running = Launch(program, Line(words), EnvironmentWith(added),
                        {its_in.Get(), its_out.Get(), its_errors.Get()});
  its_in.Close();
  its_out.Close();
  its_errors.Close();

  // These pipes only wait, so each one has a thread. They end with the program.
  std::atomic<Clock::rep> last = Clock::now().time_since_epoch().count();
  const auto alive = [&last] {
    last = Clock::now().time_since_epoch().count();
  };
  const auto read = [&alive](HANDLE from, std::string& text) {
    std::array<char, 4096> piece = {};
    DWORD got = 0;
    while (ReadFile(from, piece.data(), static_cast<DWORD>(piece.size()), &got,
                    nullptr) != 0) {
      if (text.size() < kMostOutput) text.append(piece.data(), got);
      alive();
    }
  };
  std::thread says([&] {
    read(out.Get(), answer.output);
  });
  std::thread complains([&] {
    read(errors.Get(), answer.error);
  });
  std::thread gives([&, to = std::move(in)]() mutable {
    std::array<char, 65536> buffer = {};
    std::uintmax_t total = 0;
    while (true) {
      input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
      const auto size = static_cast<DWORD>(input.gcount());
      DWORD went = 0;
      // If it ended without reading all, how it ended tells why.
      if (size == 0 ||
          WriteFile(to.Get(), buffer.data(), size, &went, nullptr) == 0) {
        break;
      }
      total += went;
      alive();
      if (sent) sent(total);
    }
    to.Close();
  });

  bool ended = false;
  while (WaitForSingleObject(running.program.Get(), kLook) == WAIT_TIMEOUT) {
    const Clock::time_point heard{Clock::duration(last.load())};
    if (cancelled || Clock::now() - heard > kLongestSilence) {
      ended = true;
      break;
    }
  }
  DWORD status = 0;
  if (!ended) GetExitCodeProcess(running.program.Get(), &status);
  // Nothing that it started goes on, so the threads end.
  running.group.Close();
  says.join();
  complains.join();
  gives.join();
  if (ended) return std::nullopt;
  return static_cast<int>(status);
}

}  // namespace mandua::sync

#endif
