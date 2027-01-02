#ifdef _WIN32

#include <windows.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "sync/ssh.h"
#include "test_directory.h"

namespace {

using mandua::sync::Ssh;

std::string StandIn() {
  std::wstring path(32768, L'\0');
  path.resize(GetModuleFileNameW(nullptr, path.data(),
                                 static_cast<DWORD>(path.size())));
  return (std::filesystem::path(path).parent_path() / "ssh-stand-in.exe")
      .string();
}

Ssh::Place At(const std::string& host, const std::string& password) {
  return {host, 22, "ana", password};
}

}  // namespace

TEST_CASE("on Windows, ssh gets the password and what it has to read") {
  const std::atomic<bool> never = false;
  const Ssh ssh(StandIn(), At("192.0.2.50", "river \xc3\xb1 stone"), never);
  const auto answer = ssh.Run("echo \"it's\" \\here\n");
  CHECK(answer.status == 7);
  CHECK(answer.output == "sh -s|18|echo \"it's\" \\here\n");

  // More than what fits in a pipe, and a command with quotes.
  const TemporaryDirectory directory;
  const auto file = directory.Path() / "big";
  std::ofstream(file, std::ios::binary) << std::string(3'000'000, 'x');
  std::uintmax_t sent = 0;
  // It ends with 7, which is no success.
  CHECK_THROWS(ssh.Copy(file, "there", [&sent](std::uintmax_t all) {
    sent = all;
  }));
  CHECK(sent == 3'000'000);
}

TEST_CASE("on Windows, what ssh says is told apart") {
  const std::atomic<bool> never = false;
  CHECK_THROWS_AS(Ssh(StandIn(), At("192.0.2.50", "wrong"), never).Run("x"),
                  mandua::sync::NotLetIn);
  CHECK_THROWS_AS(Ssh(StandIn(), At("other.example.org", ""), never).Run("x"),
                  mandua::sync::OtherKey);
  CHECK_THROWS(Ssh("C:\\nothing.exe", At("192.0.2.50", ""), never).Run("x"));
}

TEST_CASE("on Windows, the ssh of the system can be used") {
  std::wstring system(MAX_PATH, L'\0');
  system.resize(GetSystemDirectoryW(system.data(), MAX_PATH));
  if (!std::filesystem::exists(std::filesystem::path(system) / "OpenSSH" /
                               "ssh.exe")) {
    SKIP("There is none, as in Wine");
  }
  CHECK(Ssh::IsPossible());
}

TEST_CASE("on Windows, ssh can be cancelled") {
  std::atomic<bool> cancelled = false;
  std::thread later([&cancelled] {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    cancelled = true;
  });
  const auto before = std::chrono::steady_clock::now();
  CHECK_THROWS_AS(
      Ssh(StandIn(), At("silent.example.org", ""), cancelled).Run("x"),
      mandua::sync::Cancelled);
  CHECK(std::chrono::steady_clock::now() - before < std::chrono::seconds(10));
  later.join();
}

#endif
