#include "mandua/sync/away.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <thread>
#include <utility>

#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/sync.h"

#include "sync/crypto.h"
#include "sync/reach.h"

namespace mandua::sync {
namespace {

AwayState Known(const std::filesystem::path& root) {
  AwayState state;
  try {
    if (const auto config = LoadConfig(root)) {
      state.away = config->server.away;
      // Without its certificate, nothing would say that it is the same one.
      state.possible =
          !state.away.id.empty() && !config->server.fingerprint.empty();
    }
  } catch (const std::exception& error) {
    state.error = error.what();
  }
  return state;
}

void Tell(const std::filesystem::path& root, Remote& remote,
          const std::vector<std::string>& relays) {
  remote.ChooseRelays(relays);
  LearnTheWay(root, remote);
}

// Connects to a relay as a device that nobody knows, which nobody looks for.
void Try(const std::string& relay, const std::atomic<bool>& leaving) {
  constexpr auto longest = std::chrono::seconds(10);
  constexpr auto pause = std::chrono::milliseconds(50);
  constexpr std::size_t secret = 32;
  const auto reach = Reach::Serve(RandomBytes(secret), {relay}, "127.0.0.1:1");
  const auto end = std::chrono::steady_clock::now() + longest;
  while (reach->State() == Reach::Way::kNone) {
    if (leaving || std::chrono::steady_clock::now() > end) {
      throw std::runtime_error(
          Tr("That relay does not answer, or does not let you in"));
    }
    std::this_thread::sleep_for(pause);
  }
}

}  // namespace

std::vector<std::string> AwayExplanation() {
  return {
      Tr("To find each other over the internet, your devices need a relay: a "
         "computer that introduces them. Usually your notes then go straight "
         "from one to the other. If they cannot, they pass through the relay, "
         "sealed: it cannot read them."),
      Tr("The relay sees the internet address of your devices, when they "
         "connect and how much they send. It is run by n0, the makers of iroh, "
         "which Mandu'a uses for this.")};
}

std::string AwayPage() {
  std::string page = "```mermaid\nflowchart LR\n  A[\"" + Tr("This device") +
                     "\"] -- \"" + Tr("sealed") + "\" --- R((\"" + Tr("Relay") +
                     "\"))\n  R -- \"" + Tr("sealed") + "\" --- B[\"" +
                     Tr("Always-on device") + "\"]\n  A -. \"" +
                     Tr("directly, if they can") + "\" .- B\n```\n\n";
  page += Tr("At home your devices find each other by themselves, and nobody "
             "else takes part. Elsewhere they need somebody that both can "
             "reach, to learn where the other is. That is the relay.") +
          "\n\n## " + Tr("What each one can see") + "\n\n| " + Tr("Who") +
          " | " + Tr("What they see") + " |\n| --- | --- |\n";
  const auto row = [&page](const std::string& who, const std::string& what) {
    page += "| **" + who + "** | " + what + " |\n";
  };
  row(Tr("Your devices"), Tr("Your notes."));
  row(Tr("Always-on device"),
      Tr("No text and no name of a note. Only how many there are, how big, and "
         "when they change."));
  row(Tr("Relay"),
      Tr("The internet address of your devices, when they connect and how much "
         "they send. Nothing of what is inside."));
  row(Tr("Others on the way"),
      Tr("That your devices connect to a relay, or to each other."));
  page +=
      "\n## " + Tr("How it is encrypted") + "\n\n" +
      Tr("Each note is sealed on your device before it leaves, with a key "
         "that only your devices have (XChaCha20-Poly1305).") +
      "\n\n" +
      Tr("It travels inside two more layers: one that only your always-on "
         "device can open (TLS 1.3), and one between both ends of the way "
         "(QUIC, by iroh). Both agree on their keys with X25519 and "
         "ML-KEM-768, so that not even a quantum computer could open later "
         "what somebody keeps today.") +
      "\n\n## " + Tr("A relay of your own") + "\n\n" +
      Tr("Who has a server on the internet can use a relay there instead, "
         "and then nobody else takes part. The guide of Mandu'a says how.") +
      "\n\n## " + Tr("Only at home") + "\n\n" +
      Tr("Nothing leaves your network. What you write elsewhere stays on "
         "that device, and synchronizes when you are back.") +
      "\n\n" +
      Tr("You can change this whenever you want, in Devices, on any of "
         "them.") +
      "\n";
  return page;
}

std::vector<std::string> PublicRelays() {
  return {
      "https://euc1-1.relay.n0.iroh.link", "https://use1-1.relay.n0.iroh.link",
      "https://usw1-1.relay.n0.iroh.link", "https://aps1-1.relay.n0.iroh.link"};
}

std::string ReadRelay(std::string_view typed) {
  constexpr std::string_view blank = " \t\r\n";
  const auto first = typed.find_first_not_of(blank);
  std::string relay(
      first == std::string_view::npos
          ? std::string_view()
          : typed.substr(first, typed.find_last_not_of(blank) - first + 1));
  // The keyboard of a phone may begin with a capital.
  const auto scheme = relay.find("://");
  if (scheme == std::string::npos) {
    if (!relay.empty()) relay.insert(0, "https://");
  } else {
    std::transform(relay.begin(),
                   relay.begin() + static_cast<std::ptrdiff_t>(scheme),
                   relay.begin(), [](unsigned char c) {
                     return static_cast<char>(std::tolower(c));
                   });
  }
  if (relay.empty() || !AreRelays({relay})) {
    throw std::invalid_argument(
        Tr("A relay has an address such as https://relay.example.org"));
  }
  return relay;
}

std::string AwayLabel(const Away& away) {
  if (!away.chosen) return Tr("Not chosen yet: only at home");
  if (away.relays.empty()) return Tr("Only at home");
  return away.relays == PublicRelays() ? Tr("Anywhere, with the relay of n0")
                                       : Tr("Anywhere, with your own relay");
}

bool AsksAboutAway(const std::filesystem::path& root) {
  const auto state = Known(root);
  return state.possible && !state.away.chosen;
}

void ChooseAway(const std::filesystem::path& root,
                const std::vector<std::string>& relays) {
  const auto config = LoadConfig(root);
  if (!config) throw std::runtime_error(Tr("Synchronization is not set up"));
  Tell(root, *Connect(config->server), relays);
}

AwayChoice::AwayChoice(std::filesystem::path root,
                       std::function<void()> changed)
    : root_(std::move(root)),
      changed_(std::move(changed)),
      state_(Known(root_)) {}

AwayChoice::~AwayChoice() {
  {
    const std::lock_guard lock(mutex_);
    leaving_ = true;
    if (remote_) remote_->Cancel();
  }
  if (worker_.joinable()) worker_.join();
}

AwayState AwayChoice::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
}

void AwayChoice::Choose(std::vector<std::string> relays) {
  Start(std::move(relays), /*check=*/false);
}

void AwayChoice::UseOwn(std::string_view typed) {
  std::string relay;
  try {
    relay = ReadRelay(typed);
  } catch (const std::exception& error) {
    const std::lock_guard lock(mutex_);
    if (!state_.busy) state_.error = error.what();
    return;
  }
  Start({std::move(relay)}, /*check=*/true);
}

void AwayChoice::Start(std::vector<std::string> relays, bool check) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy || !state_.possible) return;
    try {
      const auto config = LoadConfig(root_);
      if (!config) return;
      remote_ = Connect(config->server);
    } catch (const std::exception& error) {
      state_.error = error.what();
      return;
    }
    state_.busy = true;
    state_.error.clear();
  }
  if (worker_.joinable()) worker_.join();
  worker_ =
      std::thread([this, check, remote = remote_, relays = std::move(relays)] {
        std::string error;
        try {
          if (check) Try(relays.front(), leaving_);
          Tell(root_, *remote, relays);
        } catch (const std::exception& problem) {
          error = problem.what();
        }
        auto next = Known(root_);
        if (!error.empty()) next.error = std::move(error);
        {
          const std::lock_guard lock(mutex_);
          state_ = std::move(next);
        }
        if (changed_) changed_();
      });
}

}  // namespace mandua::sync
