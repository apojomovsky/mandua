#include "mandua/sync/auto_sync.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"
#include "mandua/workspace.h"

#include "known_server.h"
#include "test_directory.h"

namespace {

using mandua::sync::AutoState;
using mandua::sync::AutoSync;
using mandua::sync::Job;
using mandua::sync::Report;
using mandua::sync::Timing;
using std::chrono::milliseconds;

constexpr Timing kFast{milliseconds(30), milliseconds(60000),
                       milliseconds(2000)};

// A job that only counts.
struct Counter {
  std::atomic<int> runs{0};
  std::atomic<bool> ready{true};
  std::atomic<bool> fail{false};

  Job Make() {
    return {[this] {
              return ready.load();
            },
            [this](const mandua::sync::ProgressListener&) {
              ++runs;
              if (fail) throw std::runtime_error("unreachable");
              Report report;
              report.downloaded = {"a.md"};
              return report;
            },
            {}};
  }
};

template <typename Condition>
bool Eventually(Condition condition) {
  for (int i = 0; i < 500; ++i) {
    if (condition()) return true;
    std::this_thread::sleep_for(milliseconds(5));
  }
  return false;
}

void Settle() {
  std::this_thread::sleep_for(milliseconds(150));
}

}  // namespace

TEST_CASE("automatic sync runs at start and once per burst of changes") {
  Counter job;
  AutoSync sync(job.Make(), {}, true, kFast);
  REQUIRE(Eventually([&] {
    return job.runs == 1;
  }));
  for (int i = 0; i < 5; ++i) sync.Changed();
  REQUIRE(Eventually([&] {
    return job.runs == 2;
  }));
  Settle();
  REQUIRE(job.runs == 2);
}

TEST_CASE("automatic sync looks for remote changes periodically") {
  Counter job;
  const AutoSync sync(job.Make(), {}, true,
                      {milliseconds(10), milliseconds(20), milliseconds(2000)});
  REQUIRE(Eventually([&] {
    return job.runs >= 3;
  }));
}

TEST_CASE("disabled automatic sync runs only when asked") {
  Counter job;
  AutoSync sync(job.Make(), {}, false, kFast);
  sync.Changed();
  Settle();
  REQUIRE(job.runs == 0);
  REQUIRE(sync.Run()->downloaded.size() == 1);
  sync.Request();
  REQUIRE(Eventually([&] {
    return job.runs == 2;
  }));
  sync.SetEnabled(true);
  REQUIRE(Eventually([&] {
    return job.runs == 3;
  }));
}

TEST_CASE("automatic sync reports failures and progress") {
  Counter job;
  job.fail = true;
  std::mutex mutex;
  std::string error;
  AutoSync sync(
      job.Make(),
      [&](const mandua::sync::AutoStatus& status) {
        const std::lock_guard lock(mutex);
        if (status.state == AutoState::kFailed) error = status.error;
      },
      false, kFast);
  REQUIRE_THROWS_AS(sync.Run(), std::runtime_error);
  const std::lock_guard lock(mutex);
  REQUIRE(error == "unreachable");
}

TEST_CASE("nothing runs for a folder that was never set up") {
  Counter job;
  job.ready = false;
  AutoSync sync(job.Make(), {}, true, kFast);
  sync.Changed();
  REQUIRE_FALSE(sync.Run());
  REQUIRE(job.runs == 0);
}

TEST_CASE("closing sends a change that was still waiting") {
  Counter job;
  {
    AutoSync sync(
        job.Make(), {}, true,
        {milliseconds(60000), milliseconds(60000), milliseconds(2000)});
    REQUIRE(Eventually([&] {
      return job.runs == 1;
    }));
    sync.Changed();
  }
  REQUIRE(job.runs == 2);
}

TEST_CASE("an unresponsive run is cancelled when closing") {
  std::mutex mutex;
  std::condition_variable wake;
  bool cancelled = false;
  std::atomic<bool> running{false};
  const auto start = std::chrono::steady_clock::now();
  {
    const AutoSync sync(
        {[] {
           return true;
         },
         [&](const mandua::sync::ProgressListener&) -> Report {
           running = true;
           std::unique_lock lock(mutex);
           wake.wait(lock, [&] {
             return cancelled;
           });
           throw std::runtime_error("cancelled");
         },
         [&] {
           const std::lock_guard lock(mutex);
           cancelled = true;
           wake.notify_all();
         }},
        {}, true, {milliseconds(10), milliseconds(60000), milliseconds(50)});
    REQUIRE(Eventually([&] {
      return running.load();
    }));
  }
  REQUIRE(std::chrono::steady_clock::now() - start < std::chrono::seconds(3));
}

TEST_CASE("devices converge through their automatic sync") {
  TemporaryDirectory storage;
  TemporaryDirectory first;
  TemporaryDirectory second;
  const std::string token = "a-token-long-enough";
  mandua::sync::ServerStore store{storage.Path() / "server.sqlite"};
  LetIn(storage.Path() / "server.sqlite", token);
  mandua::sync::HttpServer http{store, "for-whoever-joins"};
  const int port = http.Bind("127.0.0.1", 0);
  std::thread server([&] {
    http.Serve();
  });
  http.WaitUntilReady();
  const std::string url = "http://127.0.0.1:" + std::to_string(port);
  const auto remote = mandua::sync::Connect({url, token});
  const auto vault =
      mandua::sync::CreateVault(*remote, "correct horse", {1, 8U << 10U});
  for (const auto* root : {&first, &second}) {
    mandua::sync::SaveConfig(root->Path(), {{url, token}, vault.key});
  }

  {
    mandua::Workspace writer(first.Path());
    mandua::Workspace reader(second.Path());
    AutoSync sending(mandua::sync::DeviceJob(first.Path()), {}, true, kFast);
    AutoSync receiving(
        mandua::sync::DeviceJob(second.Path()), {}, true,
        {milliseconds(10), milliseconds(30), milliseconds(2000)});
    writer.OnChange([&] {
      sending.Changed();
    });
    const auto id = writer.Create("shared");
    REQUIRE(Eventually([&] {
      return reader.Read(id).has_value();
    }));
  }
  http.Stop();
  server.join();
}

TEST_CASE("a folder without configuration has no device job") {
  TemporaryDirectory temporary;
  REQUIRE_FALSE(mandua::sync::DeviceJob(temporary.Path()).ready());
  REQUIRE_FALSE(std::filesystem::exists(temporary.Path() / ".mandua"));
}

TEST_CASE("an unreachable server is told apart from one that refuses") {
  TemporaryDirectory storage;
  TemporaryDirectory device;
  mandua::sync::ServerStore store{storage.Path() / "server.sqlite"};
  mandua::sync::HttpServer http{store, "a-token-long-enough"};
  const int port = http.Bind("127.0.0.1", 0);
  std::thread server([&] {
    http.Serve();
  });
  http.WaitUntilReady();
  mandua::sync::SaveConfig(
      device.Path(),
      {{"http://127.0.0.1:" + std::to_string(port), "another-long-token"},
       mandua::sync::VaultKey{}});
  mandua::sync::AutoStatus last;
  {
    AutoSync sync(
        mandua::sync::DeviceJob(device.Path()),
        [&](const mandua::sync::AutoStatus& status) {
          last = status;
        },
        false, kFast);
    REQUIRE_THROWS(sync.Run());
    REQUIRE(last.state == AutoState::kFailed);
    REQUIRE_FALSE(last.unreachable);
    http.Stop();
    server.join();
    REQUIRE_THROWS(sync.Run());
    REQUIRE(last.state == AutoState::kFailed);
    REQUIRE(last.unreachable);
  }
}

TEST_CASE("a change made while closing begins is still sent") {
  Counter job;
  std::atomic<bool> told{false};
  {
    AutoSync sync(
        job.Make(),
        [&](const mandua::sync::AutoStatus& status) {
          if (!status.finished || told.exchange(true)) return;
          // The first run ends only once the change was made and closing began.
          std::this_thread::sleep_for(milliseconds(100));
        },
        true, kFast);
    REQUIRE(Eventually([&] {
      return told.load();
    }));
    sync.Changed();
  }
  CHECK(job.runs == 2);
}
