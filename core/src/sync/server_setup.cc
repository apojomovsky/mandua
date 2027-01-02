#include "mandua/sync/server_setup.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <exception>
#include <map>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "mandua/about.h"
#include "mandua/language.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/server_store.h"

#include "sync/crypto.h"
#include "sync/home_data.h"
#include "sync/server_scripts.h"
#include "sync/ssh.h"
#include "sync/state.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// The usual one, for a server that no device knows yet.
constexpr int kPort = 8787;
constexpr int kSshPort = 22;
// Of glibc, which the program of the server needs.
constexpr std::pair kOldest = {2, 38};
// How many times the other one is brought up to date with what devices change
// meanwhile.
constexpr int kRounds = 5;
// From the home directory there.
constexpr const char* kNewPrograms = ".local/lib/mandua-server.new/";
constexpr const char* kUser = "always_on_user";
constexpr const char* kPrograms = ".local/lib/mandua-server/";
constexpr std::array kFiles = {"mandua-server", "lib/libmandua.so",
                               "lib/libmandua_reach.so"};

// A failure with its button.
class Problem : public std::runtime_error {
 public:
  Problem(ServerProblem kind, const std::string& text)
      : std::runtime_error(text), kind_(kind) {}
  [[nodiscard]] ServerProblem Kind() const { return kind_; }

 private:
  ServerProblem kind_;
};

// Where the programs are, if this is an installed one: a library of ours is in
// its folder `lib`.
fs::path InstalledPrograms() {
  fs::path folder;
  std::error_code ignored;
#if defined(__linux__) && !defined(__ANDROID__)
  Dl_info self = {};
  if (dladdr(reinterpret_cast<const void*>(&InstalledPrograms), &self) == 0 ||
      self.dli_fname == nullptr) {
    return {};
  }
  folder = fs::canonical(self.dli_fname, ignored).parent_path().parent_path();
#elif defined(_WIN32)
  // Those for Linux, which the installer puts apart.
  std::wstring self(32768, L'\0');
  self.resize(GetModuleFileNameW(nullptr, self.data(),
                                 static_cast<DWORD>(self.size())));
  folder = fs::path(self).parent_path() / "server";
#else
  return {};
#endif
  const bool whole =
      std::all_of(kFiles.begin(), kFiles.end(), [&](const char* file) {
        return fs::is_regular_file(folder / file, ignored);
      });
  return whole ? folder : fs::path();
}

using Facts = std::map<std::string, std::string>;

Facts ReadFacts(const std::string& output) {
  constexpr std::string_view start = "mandua:";
  Facts facts;
  for (std::size_t at = 0; at < output.size();) {
    const auto end = std::min(output.find('\n', at), output.size());
    const auto line = std::string_view(output).substr(at, end - at);
    const auto equals = line.find('=');
    if (line.starts_with(start) && equals != std::string_view::npos) {
      facts[std::string(line.substr(start.size(), equals - start.size()))] =
          line.substr(equals + 1);
    }
    at = end + 1;
  }
  return facts;
}

// As in "glibc 2.39". Another library says something else, or nothing.
bool IsRecent(const std::string& libc) {
  constexpr std::string_view name = "glibc ";
  if (!libc.starts_with(name)) return false;
  std::pair<int, int> version;
  const char* end = libc.data() + libc.size();
  const auto major =
      std::from_chars(libc.data() + name.size(), end, version.first);
  if (major.ec != std::errc() || major.ptr == end) return false;
  std::from_chars(major.ptr + 1, end, version.second);
  return version >= std::pair<int, int>(kOldest);
}

std::string Trimmed(const std::string& text) {
  constexpr const char* blank = " \t\r\n";
  const auto first = text.find_first_not_of(blank);
  if (first == std::string::npos) return {};
  return text.substr(first, text.find_last_not_of(blank) - first + 1);
}

Ssh::Place ReadPlace(const ServerPlace& typed) {
  Ssh::Place place{Trimmed(typed.host), kSshPort, Trimmed(typed.user),
                   typed.password};
  if (const auto colon = place.host.find(':'); colon != std::string::npos) {
    const char* end = place.host.data() + place.host.size();
    const auto read =
        std::from_chars(place.host.data() + colon + 1, end, place.port);
    if (read.ec != std::errc() || read.ptr != end || place.port <= 0 ||
        place.port > 65535) {
      place.port = 0;
    }
    place.host.resize(colon);
  }
  constexpr std::string_view good =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_";
  if (place.port == 0 || place.host.empty() || place.host.starts_with('-') ||
      place.host.find_first_not_of(good) != std::string::npos) {
    throw Problem(ServerProblem::kNoAnswer,
                  Tr("Type the name or the address of that computer, such as "
                     "192.0.2.50"));
  }
  const auto is_control = [](char c) {
    return static_cast<unsigned char>(c) < 0x20;
  };
  if (place.user.empty() || place.user.starts_with('-') ||
      std::any_of(place.user.begin(), place.user.end(), is_control) ||
      std::any_of(place.password.begin(), place.password.end(), is_control)) {
    throw Problem(
        ServerProblem::kNotLetIn,
        Tr("Type the user and the password that you have in that computer"));
  }
  place.anew = typed.anew;
  if (place.anew) Ssh::ForgetKey(place);
  return place;
}

int PortOf(const std::string& url) {
  int port = 0;
  const auto colon = url.rfind(':');
  const char* end = url.data() + url.size();
  const auto read = std::from_chars(url.data() + colon + 1, end, port);
  return read.ec == std::errc() && port > 0 ? port : kPort;
}

std::string FactOf(const Facts& facts, const char* name) {
  const auto at = facts.find(name);
  return at == facts.end() ? std::string() : at->second;
}

// All that devices get from a server, to tell whether two have the same.
struct Contents {
  std::string vault;
  std::vector<std::string> changes;
  std::vector<std::string> members;
  std::vector<std::pair<std::string, std::int64_t>> objects;
  std::vector<std::pair<std::string, std::int64_t>> records;

  bool operator==(const Contents&) const = default;
};

Contents ContentsOf(Remote& remote) {
  const auto pairs = [](const std::vector<RemoteObject>& list) {
    std::vector<std::pair<std::string, std::int64_t>> sorted;
    sorted.reserve(list.size());
    for (const auto& each : list) sorted.emplace_back(each.id, each.revision);
    std::sort(sorted.begin(), sorted.end());
    return sorted;
  };
  Contents contents;
  if (const auto vault = remote.Vault()) {
    contents.vault = vault->id + Hex(vault->lock) + Hex(vault->joining) +
                     Hex(vault->passphrase_wrap) + Hex(vault->recovery_wrap);
  }
  contents.changes = remote.Changes();
  contents.members = remote.Members();
  std::sort(contents.members.begin(), contents.members.end());
  contents.objects = pairs(remote.List());
  contents.records =
      pairs(remote.ListRecords().value_or(std::vector<RemoteObject>()));
  return contents;
}

// Whether the relays are the same, if both can tell.
bool SameRelays(ServerStore& here, Remote& there) {
  const auto away = there.WhereAway();
  if (!away) return true;
  const auto relays = here.Relays();
  return away->chosen == relays.has_value() &&
         away->relays == relays.value_or(std::vector<std::string>());
}

}  // namespace

struct ServerSetup::Work {
  // Keeps the folder served while nobody else does it.
  std::unique_ptr<HomeServer> home;
  // Only if nothing was connected before.
  std::unique_ptr<Joiner> joiner;
  // Whether what serves the folder was made here, for nobody else.
  bool begun = false;
  // Whether the folder uses the other one already.
  bool moved = false;
  // Name of this try, in the other computer.
  const std::string run = Hex(RandomBytes(16));
  // What another thread has to stop.
  std::mutex mutex;
  std::shared_ptr<Remote> waiting_for;

  void WaitFor(std::shared_ptr<Remote> remote,
               const std::atomic<bool>& cancelled) {
    const std::lock_guard lock(mutex);
    waiting_for = std::move(remote);
    if (cancelled && waiting_for) waiting_for->Cancel();
  }
};

bool ServerSetup::IsPossible() {
  return Ssh::IsPossible() && !InstalledPrograms().empty();
}

ServerSetup::ServerSetup(fs::path root, std::function<void()> changed,
                         KdfCost cost, ServerSetupOptions options,
                         ServerPurpose purpose)
    : root_(std::move(root)),
      changed_(std::move(changed)),
      cost_(cost),
      options_(std::move(options)),
      work_(std::make_unique<Work>()) {
  try {
    if (const auto config = LoadConfig(root_)) {
      state_.step = ServerStep::kPlace;
      const auto served = FindServed(root_);
      if (purpose == ServerPurpose::kUpdate) {
        state_.updating = true;
        state_.host = HostOf(config->server.url);
        state_.user = sync::State(root_).Setting(kUser).value_or("");
      } else if (!served || config->server.url != UrlHere(served->port)) {
        state_.problem = ServerProblem::kHasOne;
        state_.error = Tr("Your devices use an always-on device already");
      }
    }
  } catch (const std::exception& error) {
    state_.problem = ServerProblem::kOther;
    state_.error = error.what();
  }
  worker_ = std::thread([this] {
    Loop();
  });
}

ServerSetup::~ServerSetup() {
  {
    const std::lock_guard lock(mutex_);
    leaving_ = true;
  }
  // A vault that is being made is not abandoned, as its key was not shown.
  if (State().may_leave) Cancel();
  wake_.notify_all();
  worker_.join();
  work_->joiner.reset();
  work_->home.reset();
  if (!work_->begun || work_->moved) return;
  // Nobody else ever used it, and the folder is as it was before.
  try {
    const auto served = FindServed(root_);
    if (served && !LoadConfig(root_)) {
      ForgetServed(root_);
      fs::remove_all(ServedData(served->name));
    }
  } catch (const std::exception&) {
    // The next time it is used again.
  }
}

ServerSetupState ServerSetup::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
}

void ServerSetup::Run(ServerStep step, ServerStep meanwhile, bool may_leave,
                      std::function<void(ServerSetupState&)> task) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy || state_.step != step ||
        state_.problem == ServerProblem::kHasOne) {
      return;
    }
    state_.step = meanwhile;
    state_.busy = true;
    state_.may_leave = may_leave;
    state_.error.clear();
    state_.problem = ServerProblem::kNone;
    state_.stage = ServerStage::kLooking;
    state_.percent.reset();
    cancelled_ = false;
    task_ = std::move(task);
  }
  wake_.notify_all();
}

void ServerSetup::Loop() {
  std::unique_lock lock(mutex_);
  while (true) {
    wake_.wait(lock, [this] {
      return leaving_ || task_;
    });
    if (!task_) return;
    auto task = std::exchange(task_, {});
    auto next = state_;
    lock.unlock();
    try {
      task(next);
    } catch (const Problem& error) {
      next.problem = error.Kind();
      next.error = error.what();
    } catch (const NoAnswer& error) {
      next.problem = ServerProblem::kNoAnswer;
      next.error = error.what();
    } catch (const NotLetIn& error) {
      next.problem = ServerProblem::kNotLetIn;
      next.error = error.what();
    } catch (const OtherKey& error) {
      next.problem = ServerProblem::kOtherKey;
      next.error = error.what();
    } catch (const std::exception& error) {
      next.problem =
          cancelled_ ? ServerProblem::kCancelled : ServerProblem::kOther;
      next.error =
          cancelled_ ? Tr("Cancelled. Nothing was changed") : error.what();
    }
    // It has the password.
    task = {};
    if (next.step == ServerStep::kWorking) next.step = ServerStep::kPlace;
    next.busy = false;
    if (next.step != ServerStep::kRecovery &&
        next.step != ServerStep::kCreate) {
      next.may_leave = true;
    }
    lock.lock();
    state_ = std::move(next);
    lock.unlock();
    if (changed_) changed_();
    lock.lock();
  }
}

void ServerSetup::Tell(ServerStage stage, std::optional<int> percent) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.stage == stage && state_.percent == percent) return;
    state_.stage = stage;
    state_.percent = percent;
  }
  if (changed_) changed_();
}

void ServerSetup::Create(std::string passphrase) {
  Run(ServerStep::kCreate, ServerStep::kCreate, /*may_leave=*/false,
      [this, passphrase = std::move(passphrase)](ServerSetupState& next) {
        next.may_leave = true;
        if (!work_->home) {
          work_->begun = !FindServed(root_);
          work_->home = HomeServer::Create(root_);
        }
        if (!work_->joiner) {
          work_->joiner =
              std::make_unique<Joiner>(root_, work_->home->Invite());
        }
        if (work_->joiner->HasVault() && !work_->begun) {
          // Something else was begun here and not finished, with a passphrase
          // whose recovery key was shown then.
          work_->joiner->Unlock(passphrase);
          next.step = ServerStep::kPlace;
          return;
        }
        next.recovery_key = work_->joiner->Create(passphrase, cost_);
        next.step = ServerStep::kRecovery;
        next.may_leave = false;
      });
}

void ServerSetup::ConfirmSaved() {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy || state_.step != ServerStep::kRecovery) return;
    state_.recovery_key.clear();
    state_.may_leave = true;
    state_.step = ServerStep::kPlace;
  }
  if (changed_) changed_();
}

void ServerSetup::Cancel() {
  const std::lock_guard lock(mutex_);
  if (!state_.busy || state_.step != ServerStep::kWorking) return;
  cancelled_ = true;
  const std::lock_guard other(work_->mutex);
  if (work_->waiting_for) work_->waiting_for->Cancel();
}

void ServerSetup::Install(ServerPlace place) {
  {
    const std::lock_guard lock(mutex_);
    if (!state_.busy && state_.step == ServerStep::kPlace) {
      state_.host = Trimmed(place.host);
    }
  }
  Run(ServerStep::kPlace, ServerStep::kWorking, /*may_leave=*/true,
      [this, place = std::move(place)](ServerSetupState& next) {
        next.updating ? Renew(place) : Move(place);
        next.step = ServerStep::kDone;
        try {
          sync::State(root_).Set(kUser, Trimmed(place.user));
        } catch (const std::exception&) {
          // It is only to type less the next time.
        }
      });
}

fs::path ServerSetup::Programs() const {
  auto programs =
      options_.programs.empty() ? InstalledPrograms() : options_.programs;
  if (programs.empty()) {
    throw std::runtime_error(
        Tr("This installation does not have the program that it would put in "
           "the other computer"));
  }
  return programs;
}

// The data stays where it is. Until the new program is there nothing changes,
// and from then on it is not left halfway.
void ServerSetup::Renew(const ServerPlace& typed) {
  const auto place = ReadPlace(typed);
  const Ssh ssh(options_.ssh, place, cancelled_);
  const auto programs = Programs();
  auto access = LoadConfig(root_).value().server;
  // Only that computer is meant, and not another way to it.
  access.away = {};
  const int port = PortOf(access.url);
  const auto values = "port=" + std::to_string(port) + '\n' + kTogether;
  const auto seen = ReadFacts(ssh.Run(values + kFind).output);
  const std::atomic<bool> never = false;
  const Ssh to_the_end(options_.ssh, place, never);
  // Also what was prepared to look is taken away if it goes no further.
  try {
    const auto& host = place.host;
    if (FactOf(seen, "system").empty()) {
      throw Problem(
          ServerProblem::kUnsuitable,
          Tr("{0} let you in, but does not run commands for that user", host));
    }
    const auto known = HostOf(access.url);
    const bool same = known == host || known == FactOf(seen, "address");
    if (!same || FactOf(seen, "installed") != "yes") {
      throw Problem(
          ServerProblem::kUnsuitable,
          Tr("Your always-on device is not there for that user. It is "
             "at {0}, with the user that set it up.",
             known));
    }
    if (!IsRecent(FactOf(seen, "libc"))) {
      throw Problem(ServerProblem::kUnsuitable,
                    Tr("The Linux of that computer is too old, or of another "
                       "kind. It needs one such as Debian 13, Ubuntu 24.04 or "
                       "Fedora 39, or a later one."));
    }
    if (FactOf(seen, "ready") != "yes") {
      throw std::runtime_error(Tr("That user cannot write files there"));
    }
    Tell(ServerStage::kInstalling);
    for (const char* file : kFiles) {
      ssh.Copy(programs / file, std::string(kNewPrograms) + file, {});
    }
    if (cancelled_) throw Cancelled(Tr("Cancelled. Nothing was changed"));
  } catch (const std::exception&) {
    try {
      static_cast<void>(to_the_end.Run(values + kTidy));
    } catch (const std::exception&) {
      // The next try takes its place.
    }
    throw;
  }
  Tell(ServerStage::kTelling);
  const auto done =
      ReadFacts(to_the_end.Run(values + kKeeping + kRenew).output);
  const auto problem = FactOf(done, "problem");
  if (problem == "space") {
    throw std::runtime_error(
        Tr("There is no room in that computer for a copy of its data, so it "
           "was not updated. It goes on with the version of before."));
  }
  if (FactOf(done, "running") != "yes") {
    const auto said = FactOf(done, "said");
    const auto reason =
        Tr("The new version did not start there, so it goes on with the one "
           "of before");
    throw std::runtime_error(said.empty() ? reason : reason + ": " + said);
  }
  const auto until = Clock::now() + options_.answering;
  constexpr auto pause = std::chrono::milliseconds(200);
  while (true) {
    try {
      const auto remote = Connect(access);
      static_cast<void>(remote->Vault());
      if (remote->BuildThere() == BuildStamp()) return;
    } catch (const Unreachable&) {
      // It has just begun.
    }
    if (Clock::now() > until) {
      throw Problem(ServerProblem::kUnreachable,
                    Tr("It was updated, but this computer cannot reach it yet. "
                       "Synchronize in a while to see that it works."));
    }
    std::this_thread::sleep_for(pause);
  }
}

// Nothing of this computer changes until the other one has everything. From
// then on it cannot fail: what is left is done by any synchronization.
void ServerSetup::Move(const ServerPlace& typed) {
  const auto place = ReadPlace(typed);
  const Ssh ssh(options_.ssh, place, cancelled_);
  // No other program may be serving the notes now.
  if (!work_->home) work_->home = HomeServer::Resume(root_);
  const auto served = FindServed(root_);
  if (!served) {
    throw std::runtime_error(Tr("This computer does not serve these notes"));
  }
  const auto directory = ServedData(served->name);
  const auto database = ServerDatabase(directory);
  // Devices that know the server look for it at its port.
  const int port = options_.port != 0 ? options_.port
                   : work_->joiner    ? kPort
                                      : served->port;
  const auto programs = Programs();
  const auto values =
      "run=" + work_->run + "\nport=" + std::to_string(port) + '\n' + kTogether;

  const auto seen = ReadFacts(ssh.Run(values + kLook).output);
  const auto fact = FactOf;
  const auto& host = place.host;
  if (fact(seen, "system").empty()) {
    throw Problem(
        ServerProblem::kUnsuitable,
        Tr("{0} let you in, but does not run commands for that user", host));
  }
  if (fact(seen, "system") != "Linux") {
    throw Problem(ServerProblem::kUnsuitable, Tr("{0} needs Linux", host));
  }
  if (fact(seen, "machine") != "x86_64") {
    throw Problem(ServerProblem::kUnsuitable,
                  Tr("That computer has a processor that is not supported yet. "
                     "It needs one from Intel or AMD."));
  }
  if (fact(seen, "state") == "taken") {
    throw Problem(ServerProblem::kTaken,
                  Tr("That computer already keeps notes for other devices. To "
                     "join them, get a code from one of those."));
  }
  if (!IsRecent(fact(seen, "libc"))) {
    throw Problem(ServerProblem::kUnsuitable,
                  Tr("The Linux of that computer is too old, or of another "
                     "kind. It needs one such as Debian 13, Ubuntu 24.04 or "
                     "Fedora 39, or a later one."));
  }
  if (fact(seen, "port") == "used") {
    throw std::runtime_error(
        Tr("Another program of that computer uses port {0}, which Mandu'a "
           "needs there",
           port));
  }
  if (fact(seen, "ready") != "yes") {
    throw std::runtime_error(Tr("That user cannot write files there"));
  }

  try {
    // As the others will reach it. What ssh reached is a number, which phones
    // understand where a name may mean nothing to them.
    std::vector<std::string> addresses = {fact(seen, "address"), host};
    if (addresses[0].empty() ||
        addresses[0].find_first_not_of("0123456789.") != std::string::npos) {
      addresses.erase(addresses.begin());
    }
    if (!options_.allow_here && IsThisDevice(addresses.front())) {
      throw Problem(ServerProblem::kUnsuitable,
                    Tr("That is this computer. Type the address of the one "
                       "that is always on."));
    }
    Tell(ServerStage::kInstalling);
    for (const char* file : kFiles) {
      ssh.Copy(programs / file, std::string(kNewPrograms) + file, {});
    }
    auto access = work_->joiner ? work_->joiner->Access()
                                : LoadConfig(root_).value().server;
    // Only that computer is meant, and not this one over a relay.
    access.away = {};
    for (int round = 0;; ++round) {
      if (round == kRounds) {
        throw std::runtime_error(
            Tr("Your devices are changing notes all the time. Try again in a "
               "while"));
      }
      Tell(ServerStage::kSending, 0);
      const auto copy = BackUp(directory);
      const auto size = std::max<std::uintmax_t>(fs::file_size(copy), 1);
      ssh.Copy(copy,
               std::string(round == 0 ? kNewPrograms : kPrograms) + "copy",
               [&](std::uintmax_t sent) {
                 Tell(ServerStage::kSending,
                      static_cast<int>(std::min(sent, size) * 100 / size));
               });
      const auto begun = ReadFacts(ssh.Run(values + kKeeping + kBegin).output);
      const auto problem = fact(begun, "problem");
      if (problem == "taken") {
        throw Problem(ServerProblem::kTaken,
                      Tr("That computer already keeps notes for other devices. "
                         "To join them, get a code from one of those."));
      }
      if (problem == "keep") {
        throw Problem(ServerProblem::kUnsuitable,
                      Tr("That computer does not let this user keep a program "
                         "running. Whoever manages it can allow it."));
      }
      if (fact(begun, "running") != "yes") {
        const auto said = fact(begun, "said");
        throw std::runtime_error(
            said.empty()
                ? Tr("Mandu'a did not start in that computer")
                : Tr("Mandu'a did not start in that computer: {0}", said));
      }

      std::shared_ptr<Remote> there;
      const auto until = Clock::now() + options_.answering;
      while (!there) {
        for (const auto& address : addresses) {
          access.url = "https://" + address + ":" + std::to_string(port);
          std::shared_ptr<Remote> remote = Connect(access);
          work_->WaitFor(remote, cancelled_);
          try {
            static_cast<void>(remote->Vault());
          } catch (const Unreachable&) {
            continue;
          }
          // This computer has the same key, and answers to who looks for it in
          // the network: it is not the one that is meant.
          if (!remote->FoundAt().empty()) continue;
          there = std::move(remote);
          break;
        }
        if (cancelled_) throw Cancelled(Tr("Cancelled. Nothing was changed"));
        if (!there && Clock::now() > until) {
          throw Problem(ServerProblem::kUnreachable,
                        Tr("Mandu'a works in that computer, but this one "
                           "cannot reach it. Its firewall may block port {0}.",
                           port));
        }
      }

      Held held(database);
      ServerStore here(database);
      if (ContentsOf(here) != ContentsOf(*there) || !SameRelays(here, *there)) {
        continue;
      }
      // After this nothing goes back.
      if (cancelled_) throw Cancelled(Tr("Cancelled. Nothing was changed"));
      if (work_->joiner) work_->joiner->Save();
      MoveServer(root_, access.url);
      held.Keep();
      work_->moved = true;
      break;
    }
  } catch (const std::exception&) {
    work_->WaitFor(nullptr, cancelled_);
    bool leaving = false;
    {
      const std::lock_guard lock(mutex_);
      leaving = leaving_;
    }
    if (!leaving) {
      try {
        const std::atomic<bool> never = false;
        static_cast<void>(
            Ssh(options_.ssh, place, never).Run(values + kTakeAway));
      } catch (const std::exception&) {
        // It is left there, used by nobody, until the next try.
      }
    }
    throw;
  }

  work_->home.reset();
  try {
    ForgetServed(root_);
  } catch (const std::exception&) {
    // It is held, so it is not used again.
  }
  const bool first = work_->joiner != nullptr;
  Tell(first ? ServerStage::kSending : ServerStage::kTelling);
  constexpr auto busy = std::chrono::milliseconds(200);
  for (int attempt = 0; attempt < 50 && !cancelled_; ++attempt) {
    try {
      const auto config = LoadConfig(root_).value();
      std::shared_ptr<Remote> there = Connect(config.server);
      work_->WaitFor(there, cancelled_);
      Synchronize(root_, *there, config.key, [&](const Progress& progress) {
        if (!first || !progress.sending || progress.total == 0) return;
        Tell(ServerStage::kSending,
             static_cast<int>(progress.done * 100 / progress.total));
      });
      break;
    } catch (const Busy&) {
      // The app is at it.
      std::this_thread::sleep_for(busy);
    } catch (const std::exception&) {
      // It is tried again by itself, as always.
      break;
    }
  }
  work_->WaitFor(nullptr, cancelled_);
}

StepText TextOf(const ServerSetupState& state) {
  if (state.updating) {
    if (state.step == ServerStep::kDone) {
      return {Tr("Your always-on device is up to date"),
              Tr("It goes on passing changes between your devices.")};
    }
    if (state.step == ServerStep::kWorking) {
      return {Tr("Updating {0}", state.host),
              Tr("You can close this window meanwhile.")};
    }
    return {Tr("Update your always-on device"),
            Tr("Type your password there again, as it is not kept. The data "
               "there is copied first. If the new version does not start, the "
               "one of before goes on.")};
  }
  switch (state.step) {
    case ServerStep::kCreate:
      return {Tr("Choose a passphrase"),
              Tr("A few words that you will remember. Your computer asks for "
                 "them when you add a device.")};
    case ServerStep::kRecovery:
      return {Tr("Save your recovery sheet"),
              Tr("If you forget the passphrase, only this page helps. Print "
                 "it, and keep it away from your devices.")};
    case ServerStep::kPlace:
      return {Tr("Which computer is always on?"),
              Tr("It works while the others are off, and cannot read your "
                 "notes. It needs Linux, with SSH turned on. The password is "
                 "not kept.")};
    case ServerStep::kWorking:
      return {Tr("Setting up {0}", state.host),
              Tr("You can close this window meanwhile.")};
    case ServerStep::kDone:
      break;
  }
  return {Tr("Your always-on device is ready"),
          Tr("It passes changes between your devices, also while this computer "
             "is off. The others find it by themselves.")};
}

std::string ServerGuide() {
  return Tr("Any computer that stays on will do, such as an old one at home. "
            "It needs four things.") +
         "\n\n## " + Tr("1. Linux") + "\n\n" +
         Tr("Debian 13, Ubuntu 24.04, Fedora 39, or a later one, with a "
            "processor from Intel or AMD.") +
         "\n\n## " + Tr("2. SSH turned on") + "\n\n" +
         Tr("It is how this computer enters that one. In Debian and Ubuntu, "
            "type this there:") +
         "\n\n```sh\nsudo apt install openssh-server\n```\n\n" +
         Tr("In Fedora:") +
         "\n\n```sh\nsudo systemctl enable --now sshd\n```\n\n## " +
         Tr("3. Its address") + "\n\n" +
         Tr("Type this there. It is the first number, such as 192.0.2.50:") +
         "\n\n```sh\nhostname -I\n```\n\n## " +
         Tr("4. Your user and password there") + "\n\n" +
         Tr("Those that you type to use that computer. They are not kept.") +
         "\n\n## " + Tr("What happens there") + "\n\n" +
         Tr("Mandu'a puts a small program in your home directory there, which "
            "starts with that computer. It changes nothing else. Your notes "
            "arrive encrypted, and that computer cannot read them.") +
         "\n";
}

std::vector<std::string> LinesOf(const ServerSetupState& state) {
  if (state.step != ServerStep::kWorking) return {};
  if (state.updating) {
    switch (state.stage) {
      case ServerStage::kLooking:
        return {Tr("Looking for it")};
      case ServerStage::kInstalling:
      case ServerStage::kSending:
        return {Tr("Found"), Tr("Copying the new version")};
      case ServerStage::kTelling:
        return {Tr("Found"), Tr("Copied"), Tr("Starting it")};
    }
  }
  const auto sending =
      state.percent ? Tr("Sending your notes, encrypted: {0}%", *state.percent)
                    : Tr("Sending your notes, encrypted");
  switch (state.stage) {
    case ServerStage::kLooking:
      return {Tr("Looking for it")};
    case ServerStage::kInstalling:
      return {Tr("Found"), Tr("Installing")};
    case ServerStage::kSending:
      return {Tr("Found"), Tr("Installed"), sending};
    case ServerStage::kTelling:
      break;
  }
  return {Tr("Found"), Tr("Installed"), Tr("Your notes are there, encrypted"),
          Tr("Telling your other devices")};
}

}  // namespace mandua::sync
