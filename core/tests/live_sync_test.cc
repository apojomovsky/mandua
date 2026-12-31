#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/http.h"
#include "mandua/sync/status.h"
#include "mandua/sync/sync.h"
#include "mandua/text.h"

#include "english_in.h"
#include "known_server.h"
#include "test_directory.h"

namespace {

using mandua::sync::AutoState;
using mandua::sync::AutoStatus;
using mandua::sync::AutoSync;
using mandua::sync::StatusLabel;
using std::chrono::milliseconds;
using std::chrono::seconds;
using std::chrono::steady_clock;

// Only an announcement can wake a device in time.
constexpr mandua::sync::Timing kPatient{milliseconds(30), milliseconds(600000),
                                        milliseconds(2000), milliseconds(50)};

template <typename Condition>
bool Eventually(Condition condition) {
  for (int i = 0; i < 1000; ++i) {
    if (condition()) return true;
    std::this_thread::sleep_for(milliseconds(5));
  }
  return false;
}

void Settle() {
  std::this_thread::sleep_for(milliseconds(300));
}

// Folders already set up with one server.
struct Devices {
  Devices() {
    const auto remote = mandua::sync::Connect(server.Access());
    key =
        mandua::sync::CreateVault(*remote, "correct horse", {1, 8U << 10U}).key;
    for (const auto* root : {&first, &second}) {
      mandua::sync::SaveConfig(root->Path(), {server.Access(), key});
    }
  }

  mandua::sync::Report Sync(const TemporaryDirectory& device) const {
    const auto remote = mandua::sync::Connect(server.Access());
    return mandua::sync::Synchronize(device.Path(), *remote, key);
  }

  // The first revision after a server starts is far from the one before.
  // Returns the one that both know then, from which they go one by one.
  std::int64_t Start() const {
    mandua::WriteFileAtomically(first.Path() / "start.md", "start");
    Sync(first);
    Sync(second);
    return Sync(first).cursor;
  }

  KnownServer server;
  TemporaryDirectory first;
  TemporaryDirectory second;
  mandua::sync::VaultKey key;
};

// Keeps what a device tells.
class Heard {
 public:
  AutoSync::Listener Listen() {
    return [this](const AutoStatus& status) {
      const std::lock_guard lock(mutex_);
      all_.push_back(status);
    };
  }
  int Finished() const {
    const std::lock_guard lock(mutex_);
    int count = 0;
    for (const auto& status : all_) count += status.finished ? 1 : 0;
    return count;
  }
  AutoStatus Last() const {
    const std::lock_guard lock(mutex_);
    return all_.empty() ? AutoStatus() : all_.back();
  }

 private:
  mutable std::mutex mutex_;
  std::vector<AutoStatus> all_;
};

}  // namespace

TEST_CASE("live: the server answers as soon as something changes") {
  const Devices devices;
  const auto known = devices.Start();
  mandua::WriteFileAtomically(devices.first.Path() / "a.md", "a");
  const auto cursor = devices.Sync(devices.first).cursor;
  CHECK(cursor == known + 1);
  const auto remote = mandua::sync::Connect(devices.server.Access());
  CHECK(remote->WaitForChange(0) == cursor);

  std::atomic<bool> answered{false};
  std::optional<std::int64_t> latest;
  std::thread waiting([&] {
    latest = remote->WaitForChange(cursor);
    answered = true;
  });
  Settle();
  CHECK_FALSE(answered);
  mandua::WriteFileAtomically(devices.first.Path() / "a.md", "b");
  devices.Sync(devices.first);
  CHECK(Eventually([&] {
    return answered.load();
  }));
  waiting.join();
  CHECK(latest == cursor + 1);

  auto wrong = devices.server.Access();
  wrong.token = std::string(wrong.token.size(), 'x');
  CHECK_THROWS(mandua::sync::Connect(wrong)->WaitForChange(0));
}

TEST_CASE("live: a server with devices waiting stops at once") {
  Devices devices;
  const auto remote = mandua::sync::Connect(devices.server.Access());
  std::thread waiting([&] {
    try {
      static_cast<void>(remote->WaitForChange(0));
    } catch (const std::exception&) {
      // Closed under it, which is fine too.
    }
  });
  Settle();
  const auto start = steady_clock::now();
  devices.server.Stop();
  waiting.join();
  CHECK(steady_clock::now() - start < seconds(8));
}

TEST_CASE("live: what somebody sent in between is not taken for known") {
  const Devices devices;
  const auto known = devices.Start();
  mandua::WriteFileAtomically(devices.first.Path() / "a.md", "a");
  mandua::WriteFileAtomically(devices.first.Path() / "b.md", "b");
  mandua::WriteFileAtomically(devices.second.Path() / "c.md", "c");
  const auto remote = mandua::sync::Connect(devices.server.Access());
  bool once = false;
  const auto report = mandua::sync::Synchronize(
      devices.first.Path(), *remote, devices.key,
      [&](const mandua::sync::Progress& progress) {
        // Before the second of two files.
        if (progress.done == 1 && !std::exchange(once, true)) {
          devices.Sync(devices.second);
        }
      });
  CHECK(report.uploaded.size() == 2);
  // The other device sent three: "a" came to it, "c" was sent by it.
  CHECK(report.cursor == known + 1);
  CHECK(devices.Sync(devices.first).cursor == known + 3);
}

TEST_CASE("live: a change reaches the other device without polling") {
  const Devices devices;
  devices.Start();
  Heard sending;
  Heard receiving;
  AutoSync first(mandua::sync::DeviceJob(devices.first.Path()),
                 sending.Listen(), true, kPatient);
  const AutoSync second(mandua::sync::DeviceJob(devices.second.Path()),
                        receiving.Listen(), true, kPatient);
  REQUIRE(Eventually([&] {
    return sending.Finished() == 1 && receiving.Finished() == 1;
  }));
  Settle();
  for (const char* text : {"one", "two"}) {
    mandua::WriteFileAtomically(devices.first.Path() / "a.md", text);
    first.Changed();
    CHECK(Eventually([&] {
      std::ifstream input(devices.second.Path() / "a.md");
      return std::string(std::istreambuf_iterator<char>(input), {}) == text;
    }));
  }
  // A run ends after its notes are written, later on a busy disk.
  CHECK(Eventually([&] {
    return sending.Finished() >= 3 && receiving.Finished() >= 3;
  }));
  Settle();
  // Neither wakes up for what it did itself.
  CHECK(sending.Finished() == 3);
  CHECK(receiving.Finished() == 3);
}

TEST_CASE("live: closing does not wait for the answer of the server") {
  const Devices devices;
  Heard heard;
  const auto took = [&] {
    const AutoSync one(mandua::sync::DeviceJob(devices.first.Path()),
                       heard.Listen(), true, kPatient);
    REQUIRE(Eventually([&] {
      return heard.Finished() == 1;
    }));
    // It is asking for news by now, which the server answers much later.
    Settle();
    return steady_clock::now();
  }();
  CHECK(steady_clock::now() - took < seconds(3));
}

TEST_CASE("live: a server that goes away and comes back is noticed") {
  std::atomic<bool> up{true};
  std::atomic<bool> stop{false};
  std::atomic<int> runs{0};
  const mandua::sync::Job job{[] {
                                return true;
                              },
                              [&](const mandua::sync::ProgressListener&) {
                                ++runs;
                                if (!up)
                                  throw mandua::sync::Unreachable("gone");
                                return mandua::sync::Report();
                              },
                              {},
                              [&](std::int64_t) -> std::optional<std::int64_t> {
                                const bool before = up;
                                for (int i = 0; i < 20 && up == before && !stop;
                                     ++i) {
                                  std::this_thread::sleep_for(milliseconds(5));
                                }
                                if (!up)
                                  throw mandua::sync::Unreachable("gone");
                                return 0;
                              },
                              [&] {
                                stop = true;
                              }};
  Heard heard;
  const AutoSync sync(job, heard.Listen(), true, kPatient);
  REQUIRE(Eventually([&] {
    return heard.Last().state == AutoState::kIdle;
  }));
  up = false;
  CHECK(Eventually([&] {
    return heard.Last().state == AutoState::kFailed;
  }));
  CHECK(heard.Last().unreachable);
  Settle();
  // Once is enough to know.
  CHECK(runs == 2);
  up = true;
  CHECK(Eventually([&] {
    return heard.Last().state == AutoState::kIdle;
  }));
  Settle();
  CHECK(runs == 3);
}

TEST_CASE("live: a server that cannot announce changes is left alone") {
  std::atomic<int> waits{0};
  std::atomic<int> runs{0};
  const mandua::sync::Job job{[] {
                                return true;
                              },
                              [&](const mandua::sync::ProgressListener&) {
                                ++runs;
                                return mandua::sync::Report();
                              },
                              {},
                              [&](std::int64_t) -> std::optional<std::int64_t> {
                                ++waits;
                                return std::nullopt;
                              },
                              {}};
  const AutoSync sync(job, {}, true, kPatient);
  REQUIRE(Eventually([&] {
    return waits >= 1;
  }));
  Settle();
  CHECK(waits <= 4);
  CHECK(runs == 1);
}

TEST_CASE("live: changes that were not sent yet are told") {
  std::atomic<bool> up{true};
  Heard heard;
  AutoSync sync({[] {
                   return true;
                 },
                 [&](const mandua::sync::ProgressListener&) {
                   if (!up) throw mandua::sync::Unreachable("gone");
                   return mandua::sync::Report();
                 },
                 {}},
                heard.Listen(), true,
                {milliseconds(200), milliseconds(600000), milliseconds(2000)});
  REQUIRE(Eventually([&] {
    return heard.Finished() == 1;
  }));
  CHECK_FALSE(heard.Last().unsent);
  REQUIRE(heard.Last().synced_at);
  sync.Changed();
  CHECK(Eventually([&] {
    return heard.Last().unsent && heard.Last().state == AutoState::kIdle;
  }));
  CHECK_FALSE(heard.Last().finished);
  CHECK(Eventually([&] {
    return heard.Finished() == 2 && !heard.Last().unsent;
  }));
  up = false;
  sync.Changed();
  CHECK(Eventually([&] {
    return heard.Finished() == 3;
  }));
  CHECK(heard.Last().unsent);
  CHECK(heard.Last().synced_at);
  up = true;
  sync.Request();
  CHECK(Eventually([&] {
    return heard.Finished() == 4 && !heard.Last().unsent;
  }));
}

TEST_CASE("live: files that did not change are not read, others always are") {
  const Devices devices;
  const auto file = devices.first.Path() / "a.png";
  mandua::WriteFileAtomically(file, "one");
  devices.Sync(devices.first);
  // Written just now, so its times say nothing yet.
  const auto age = [&] {
    std::this_thread::sleep_for(milliseconds(2100));
  };
  age();
  devices.Sync(devices.first);
  devices.Sync(devices.first);
  CHECK(devices.Sync(devices.first).uploaded.empty());

  // Same size, and a time put back to what it was.
  const auto time = std::filesystem::last_write_time(file);
  std::ofstream(file) << "two";
  std::filesystem::last_write_time(file, time);
  CHECK(devices.Sync(devices.first).uploaded.size() == 1);
  std::ofstream(file) << "six";
  CHECK(devices.Sync(devices.first).uploaded.size() == 1);

  // A change from elsewhere arrives although the file here is as it was.
  age();
  devices.Sync(devices.first);
  devices.Sync(devices.second);
  mandua::WriteFileAtomically(devices.second.Path() / "a.png", "ten");
  devices.Sync(devices.second);
  CHECK(devices.Sync(devices.first).downloaded.size() == 1);
  age();
  devices.Sync(devices.first);
  std::filesystem::remove(file);
  mandua::WriteFileAtomically(devices.first.Path() / "b.md", "b");
  CHECK(devices.Sync(devices.first).uploaded.size() == 2);
}

TEST_CASE("status: a few words tell how the synchronization is") {
  const auto now = std::chrono::system_clock::now();
  AutoStatus status;
  CHECK(StatusLabel(status, true, now).empty());
  status.state = AutoState::kIdle;
  status.synced_at = now - seconds(3);
  CHECK(StatusLabel({}, true, now).empty());
  mandua::sync::AutoStatus local;
  local.finished = true;
  CHECK(StatusLabel(local, true, now) == "Only on this computer");
  CHECK(StatusLabel(status, true, now) == "Up to date");
  CHECK(StatusLabel(status, true, now + seconds(200)) == "Up to date");
  CHECK(StatusLabel(status, true, now + seconds(1200)) ==
        "Up to date 20 min ago");
  CHECK(StatusLabel(status, true, now + seconds(7300)) == "Up to date 2 h ago");
  CHECK(StatusLabel(status, false, now) == "Auto sync off");
  // What the next run settles worries nobody.
  status.report.pending = {{"b.md", "It changed", true}};
  CHECK(StatusLabel(status, true, now) == "Up to date");
  status.report.pending.push_back({"a.md", "Too large"});
  CHECK(StatusLabel(status, true, now) == "1 file needs a look");
  status.report.pending.clear();
  status.unsent = true;
  CHECK(StatusLabel(status, true, now) == "Changes to send");
  CHECK(StatusLabel(status, false, now) == "Changes to send");
  status.state = AutoState::kFailed;
  CHECK(StatusLabel(status, true, now) == "Changes to send");
  status.unreachable = true;
  status.unsent = false;
  CHECK(StatusLabel(status, true, now) == "Not connected");
  // Changes to send or not, somebody has to do something first.
  status.unreachable = false;
  status.refused = true;
  status.unsent = true;
  CHECK(StatusLabel(status, true, now) == "Connect again");
  status.outdated = true;
  CHECK(StatusLabel(status, true, now) == "Enter your passphrase");
  status.state = AutoState::kSyncing;
  CHECK(StatusLabel(status, true, now) == "Syncing…");
}

TEST_CASE("status: every label fits in the sidebar, in both languages") {
  const auto now = std::chrono::system_clock::now();
  std::vector<AutoStatus> all(8);
  all[0].state = AutoState::kSyncing;
  for (std::size_t i = 1; i < 5; ++i) all[i].state = AutoState::kFailed;
  all[2].unreachable = true;
  all[3].refused = true;
  all[4].outdated = true;
  for (std::size_t i = 5; i < 8; ++i) all[i].state = AutoState::kIdle;
  all[5].synced_at = now - seconds(59 * 60);
  all[6].unsent = true;
  all[7].report.pending.assign(12, {"a.md", "Too large"});
  for (const char* language : {"es", "en"}) {
    const Speaking speaking(language);
    for (const auto& status : all) {
      for (const bool automatic : {true, false}) {
        const auto label = StatusLabel(status, automatic, now);
        CAPTURE(label);
        CHECK(mandua::CountCharacters(label) <= 26);
      }
    }
  }
}

TEST_CASE("status: what is wrong is explained, with what to do") {
  const TemporaryDirectory at;
  const auto now = std::chrono::system_clock::now();
  const auto explain = [&](const AutoStatus& status) {
    return mandua::sync::Explain(at.Path(), status, now);
  };
  AutoStatus status;
  status.state = AutoState::kIdle;
  status.synced_at = now;
  CHECK_FALSE(explain(status));
  status.report.pending = {{"work/Trip.md", "A folder is there."},
                           {"b.md", "It changed", true}};
  auto told = explain(status);
  REQUIRE(told);
  CHECK(told->title == "1 file needs a look");
  REQUIRE(told->files.size() == 1);
  CHECK(told->files[0].path == "Trip");
  CHECK(told->last.starts_with("Last synchronized today at "));

  status.report = {};
  status.state = AutoState::kFailed;
  status.unreachable = true;
  std::ofstream(at.Path() / "new.md") << "x";
  told = explain(status);
  REQUIRE(told);
  CHECK(told->text.back() ==
        "Your notes are safe on this device. You can go on writing. 1 change "
        "will be sent as soon as it answers.");
  CHECK(told->button == "Try Again");
  status.unreachable = false;
  status.refused = status.outdated = true;
  CHECK(explain(status)->button == "Enter Passphrase");
  CHECK(explain(status)->action == mandua::sync::Trouble::Action::kConnect);
}

TEST_CASE("status: what is left out is told once, and when asked") {
  mandua::sync::SyncNews news;
  AutoStatus status;
  status.state = AutoState::kIdle;
  status.finished = true;
  status.report.pending = {{"a.md", "Too large"}};
  const auto first = news.Read(status);
  CHECK(first.text == "1 file needs a look");
  CHECK(first.warning);
  CHECK(news.Read(status).text.empty());
  news.Ask();
  CHECK(news.Read(status).text == "1 file needs a look");
}

TEST_CASE("status: what arrived is named, and failures are told once") {
  mandua::sync::SyncNews news;
  AutoStatus status;
  status.state = AutoState::kIdle;
  status.finished = true;
  CHECK(news.Read(status).text.empty());
  status.report.downloaded = {"home/Groceries.md"};
  CHECK(news.Read(status).text == "Received Groceries");
  status.report.trashed = {"a.md", "b.png"};
  CHECK(news.Read(status).text == "Received Groceries, removed 2 files");
  status.finished = false;
  CHECK(news.Read(status).text.empty());

  status.finished = true;
  status.report = {};
  status.report.conflicts = {"home/Groceries-conflict.md"};
  CHECK(news.Read(status).notice ==
        "Edited on two devices: your version is in Groceries-conflict (Esc to "
        "dismiss)");

  status.report = {};
  news.Ask();
  CHECK(news.Read(status).text == "Everything is up to date");
  CHECK(news.Read(status).text.empty());
  status.state = AutoState::kFailed;
  status.error = "gone";
  mandua::sync::SyncNews other;
  status.refused = true;
  CHECK(other.Read(status).text == "gone");
  status.refused = false;
  CHECK(news.Read(status).text == "Sync failed: gone");
  CHECK(news.Read(status).text.empty());
  news.Ask();
  CHECK(news.Read(status).warning);
  status.state = AutoState::kIdle;
  CHECK(news.Read(status).text == "Up to date again");
  CHECK(news.Read(status).text.empty());
  // The notice says it; "nothing new" would be wrong.
  news.Ask();
  status.report.conflicts = {"a-conflict.md"};
  CHECK(news.Read(status).text.empty());
}
