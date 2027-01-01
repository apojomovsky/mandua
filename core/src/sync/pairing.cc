// How a computer lets in a device that is beside it (specs/0046-pairing.md):
//   POST /v1/pairing   JSON {secret, name, key, receiving, credential}
//                      gives {claim, number}, and uses the secret up
//   GET  /v1/pairing   with the claim: 204 while the number is not typed, then
//                      what the device needs, or 410 if it is not let in
#include "mandua/sync/pairing.h"

#include <sodium.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/language.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/identity.h"
#include "mandua/sync/sync.h"

#include "sync/changes.h"
#include "sync/connections.h"
#include "sync/crypto.h"
#include "sync/finder.h"
#include "sync/http_library.h"
#include "sync/membership.h"
#include "sync/self.h"
#include "sync/tls.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;

constexpr const char* kPath = "/v1/pairing";
constexpr const char* kJson = "application/json";
constexpr std::string_view kLink =
    "https://apojomovsky.github.io/mandua/connect#";
// Without the letters that look like digits, and U.
constexpr std::string_view kLetters = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::size_t kAddressBytes = 4;
constexpr std::size_t kPortBytes = 2;
constexpr std::size_t kFingerprintBytes = 16;
constexpr std::size_t kSecretBytes = 5;
constexpr std::size_t kCodeBytes =
    kAddressBytes + kPortBytes + kFingerprintBytes + kSecretBytes;
// With one more byte that tells a mistake in typing.
constexpr std::size_t kCodeLetters = ((kCodeBytes + 1) * 8 + 4) / 5;
constexpr std::size_t kGroup = 5;
constexpr int kMistakes = 3;
constexpr std::size_t kLongestName = 200;
// In letters.
constexpr std::size_t kShownName = 40;
constexpr std::size_t kLongestRequest = 16384;
// Of the computer, while it shows a code. Whoever says nothing leaves threads
// for the phone, and more than those that wait are closed.
constexpr std::size_t kThreads = 8;
constexpr std::size_t kNewcomers = 6;
constexpr std::size_t kQueue = 16;
constexpr auto kBetweenQuestions = std::chrono::milliseconds(300);

char Check(std::string_view bytes) {
  return Hash(bytes, "mandua pairing code").front();
}

// Whether it does something to the text around it instead of being seen: orders
// for a terminal, ends of lines, and what turns or hides.
bool Disturbs(char32_t code) {
  return code < 0x20 || (code >= 0x7f && code < 0xa0) || code == 0x61c ||
         (code >= 0x200b && code <= 0x200f) ||
         (code >= 0x2028 && code <= 0x202e) ||
         (code >= 0x2060 && code <= 0x206f) || code == 0xfeff ||
         (code >= 0xe0000 && code < 0xe0080);
}

// What a stranger says that it is called, fit to be shown in a question.
std::string Name(const std::string& name) {
  if (name.size() > kLongestName) throw std::invalid_argument("name");
  std::string shown;
  std::size_t letters = 0;
  for (std::size_t at = 0; at < name.size() && letters < kShownName;) {
    const auto first = static_cast<unsigned char>(name[at]);
    std::size_t size = 1;
    if (first >= 0xf0) {
      size = 4;
    } else if (first >= 0xe0) {
      size = 3;
    } else if (first >= 0xc0) {
      size = 2;
    }
    const auto letter = std::string_view(name).substr(at, size);
    at += size;
    // JSON brings only whole letters.
    char32_t code = size == 1 ? first : first & (0x7fU >> size);
    for (const unsigned char c : letter.substr(1)) {
      code = (code << 6U) | (c & 0x3fU);
    }
    if (Disturbs(code)) continue;
    shown += letter;
    ++letters;
  }
  return shown;
}

bool Same(std::string_view a, std::string_view b) {
  return a.size() == b.size() && !a.empty() &&
         sodium_memcmp(a.data(), b.data(), a.size()) == 0;
}

// Digits with the zeros before.
std::string NewNumber() {
  constexpr std::uint32_t numbers = 10000;
  Initialize();
  auto digits = std::to_string(randombytes_uniform(numbers));
  return std::string(4 - digits.size(), '0') + digits;
}

std::string Write(const ServerAccess& server, const VaultKey& key) {
  std::vector<std::string> later;
  for (const auto& one : key.later) later.push_back(Hex(one));
  return Json{{"url", server.url},
              {"invitation", server.token},
              {"fingerprint", Hex(server.fingerprint)},
              {"away", server.away.id},
              {"relays", server.away.relays},
              {"relays_chosen", server.away.chosen},
              {"vault", Hex(key.vault_id)},
              {"key", Hex(key.key)},
              {"lock", Hex(key.lock)},
              {"later", later},
              {"changes", key.changes},
              {"joining", Hex(key.joining)},
              {"membership", key.membership}}
      .dump();
}

std::pair<ServerAccess, VaultKey> Read(const std::string& text) {
  const auto json = Json::parse(text);
  const auto bytes = [&json](const char* field) {
    return Unhex(json.at(field).get<std::string>());
  };
  ServerAccess server{json.at("url").get<std::string>(),
                      json.at("invitation").get<std::string>(),
                      false,
                      bytes("fingerprint"),
                      {},
                      {json.at("away").get<std::string>(),
                       json.at("relays").get<std::vector<std::string>>(),
                       json.at("relays_chosen").get<bool>()}};
  VaultKey key{bytes("vault"), bytes("key"), bytes("lock")};
  for (const auto& one : json.at("later")) {
    key.later.push_back(Unhex(one.get<std::string>()));
  }
  key.changes = json.at("changes").get<std::vector<std::string>>();
  key.joining = bytes("joining");
  key.membership = json.at("membership").get<std::string>();
  return {std::move(server), std::move(key)};
}

}  // namespace

std::string WritePairingCode(const PairingCode& code) {
  const auto address = LocalAddress(code.address);
  if (!address || code.port == 0 ||
      code.fingerprint.size() != kFingerprintBytes ||
      code.secret.size() != kSecretBytes) {
    throw std::invalid_argument(Tr("This computer is not in a local network"));
  }
  std::string bytes = *address + static_cast<char>(code.port >> 8U) +
                      static_cast<char>(code.port & 0xffU) + code.fingerprint +
                      code.secret;
  bytes += Check(bytes);
  std::string text;
  std::uint32_t held = 0;
  unsigned int bits = 0;
  const auto put = [&](std::uint32_t value) {
    if (text.size() % (kGroup + 1) == kGroup) text += '-';
    text += kLetters[value & 31U];
  };
  for (const unsigned char byte : bytes) {
    held = (held << 8U) | byte;
    for (bits += 8; bits >= 5; bits -= 5) put(held >> (bits - 5));
  }
  if (bits > 0) put(held << (5 - bits));
  return text;
}

std::string PairingLink(const PairingCode& code) {
  return std::string(kLink) + WritePairingCode(code);
}

PairingCode ReadPairingCode(std::string_view text) {
  const auto fail = [] {
    return std::invalid_argument(
        Tr("The code is not complete, or a letter is another. Look at it "
           "again"));
  };
  if (const auto start = text.find(kLink); start != std::string_view::npos) {
    text.remove_prefix(start + kLink.size());
  }
  std::string bytes;
  std::uint32_t held = 0;
  unsigned int bits = 0;
  std::size_t letters = 0;
  for (char c : text) {
    if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (c == 'O') c = '0';
    if (c == 'I' || c == 'L') c = '1';
    const auto value = kLetters.find(c);
    if (value == std::string_view::npos || ++letters > kCodeLetters) {
      throw fail();
    }
    held = (held << 5U) | static_cast<std::uint32_t>(value);
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      bytes += static_cast<char>((held >> bits) & 0xffU);
    }
  }
  if (letters != kCodeLetters || (held & ((1U << bits) - 1)) != 0 ||
      bytes.size() != kCodeBytes + 1 ||
      Check(std::string_view(bytes).substr(0, kCodeBytes)) != bytes.back()) {
    throw fail();
  }
  const auto number = [&bytes](std::size_t i) {
    return static_cast<unsigned int>(static_cast<unsigned char>(bytes[i]));
  };
  PairingCode code;
  code.address = std::to_string(number(0)) + '.' + std::to_string(number(1)) +
                 '.' + std::to_string(number(2)) + '.' +
                 std::to_string(number(3));
  code.port = static_cast<std::uint16_t>(number(4) * 256 + number(5));
  code.fingerprint =
      bytes.substr(kAddressBytes + kPortBytes, kFingerprintBytes);
  code.secret = bytes.substr(kAddressBytes + kPortBytes + kFingerprintBytes,
                             kSecretBytes);
  if (!LocalAddress(code.address) || code.port == 0) {
    throw std::invalid_argument(
        Tr("This code is not of a computer in your network"));
  }
  return code;
}

struct PairingHost::Impl {
  std::string address;
  Identity identity = NewIdentity();
  Connections connections{kNewcomers, 1};
  std::unique_ptr<httplib::SSLServer> server;
  int port = 0;
  std::thread thread;

  mutable std::mutex mutex;
  // Only one number is looked at at a time, and letting in takes a while.
  std::mutex entering;
  State state = State::kExpired;
  std::string secret;
  Clock::time_point until;
  std::optional<PairingGuest> guest;
  std::string claim;
  std::string number;
  std::string given;
  int mistakes = 0;

  // Called with the mutex. A device that asked in time is not cut off by the
  // time of the code.
  void LookAtTheClock() {
    if (state == State::kWaiting && Clock::now() >= until) {
      state = State::kExpired;
      secret.clear();
    }
  }

  void Ask(const httplib::Request& request, httplib::Response& response) {
    const auto json = Json::parse(request.body);
    PairingGuest asks{Name(json.at("name").get<std::string>()),
                      Unhex(json.at("key").get<std::string>()),
                      Unhex(json.at("receiving").get<std::string>()),
                      Unhex(json.at("credential").get<std::string>())};
    if (asks.public_key.size() != crypto_sign_PUBLICKEYBYTES ||
        !IsReceiving(asks.receiving) ||
        asks.credential.size() != Hash("", {}).size()) {
      throw std::invalid_argument("guest");
    }
    const auto shown = Unhex(json.at("secret").get<std::string>());
    const std::lock_guard lock(mutex);
    LookAtTheClock();
    if (state != State::kWaiting || !Same(shown, secret)) {
      response.status = 403;
      return;
    }
    secret.clear();
    guest = std::move(asks);
    claim = Hex(RandomBytes(32));
    number = NewNumber();
    state = State::kAsking;
    response.set_content(Json{{"claim", claim}, {"number", number}}.dump(),
                         kJson);
  }

  void Answer(const httplib::Request& request, httplib::Response& response) {
    const auto shown = request.get_header_value("Authorization");
    const std::lock_guard lock(mutex);
    if (!Same(shown, "Bearer " + claim) || claim.empty()) {
      response.status = 410;
    } else if (state == State::kAsking) {
      response.status = 204;
    } else if (state == State::kLetIn || state == State::kDone) {
      state = State::kDone;
      response.set_content(given, kJson);
    } else {
      response.status = 410;
    }
  }
};

PairingHost::PairingHost(const std::string& address)
    : impl_(std::make_unique<Impl>()) {
  auto& identity = impl_->identity;
  impl_->address = address;
  impl_->server = std::make_unique<httplib::SSLServer>([this, &identity](
                                                           SSL_CTX& context) {
    impl_->connections.Watch(context);
    return SSL_CTX_set_min_proto_version(&context, TLS1_3_VERSION) == 1 &&
           SSL_CTX_use_certificate(
               &context, ReadCertificate(identity.certificate).get()) == 1 &&
           SSL_CTX_use_PrivateKey(&context, ReadKey(identity.key).get()) == 1;
  });
  auto& server = *impl_->server;
  server.set_payload_max_length(kLongestRequest);
  server.set_read_timeout(5);
  server.set_write_timeout(5);
  server.set_keep_alive_max_count(1);
  server.new_task_queue = [] {
    return new httplib::ThreadPool(kThreads, kQueue);
  };
  server.set_exception_handler(
      [](const auto&, httplib::Response& response, const auto&) {
        response.status = 400;
      });
  server.Post(kPath, [impl = impl_.get()](const httplib::Request& request,
                                          httplib::Response& response) {
    impl->Ask(request, response);
  });
  server.Get(kPath, [impl = impl_.get()](const httplib::Request& request,
                                         httplib::Response& response) {
    impl->Answer(request, response);
  });
  impl_->port = LocalAddress(address) && server.is_valid()
                    ? server.bind_to_any_port(address)
                    : -1;
  if (impl_->port <= 0) {
    throw std::runtime_error(Tr("Cannot listen on {0}", address));
  }
  impl_->thread = std::thread([&server] {
    server.listen_after_bind();
  });
  server.wait_until_ready();
}

PairingHost::~PairingHost() {
  impl_->server->stop();
  // It would otherwise wait for whoever says nothing, or says it slowly.
  impl_->connections.CloseAll();
  impl_->thread.join();
}

PairingCode PairingHost::Offer(std::chrono::milliseconds lasts) {
  const std::lock_guard one(impl_->entering);
  const std::lock_guard lock(impl_->mutex);
  impl_->secret = RandomBytes(kSecretBytes);
  impl_->until = Clock::now() + lasts;
  impl_->guest.reset();
  impl_->claim.clear();
  impl_->number.clear();
  impl_->given.clear();
  impl_->mistakes = 0;
  impl_->state = State::kWaiting;
  return {impl_->address, static_cast<std::uint16_t>(impl_->port),
          Fingerprint(impl_->identity).substr(0, kFingerprintBytes),
          impl_->secret};
}

PairingHost::State PairingHost::Now() const {
  const std::lock_guard lock(impl_->mutex);
  impl_->LookAtTheClock();
  return impl_->state;
}

std::optional<PairingGuest> PairingHost::Guest() const {
  const std::lock_guard lock(impl_->mutex);
  return impl_->guest;
}

bool PairingHost::Enter(
    std::string_view number,
    const std::function<std::string(const PairingGuest&)>& admit) {
  const std::lock_guard one(impl_->entering);
  PairingGuest guest;
  {
    const std::lock_guard lock(impl_->mutex);
    if (impl_->state != State::kAsking) return false;
    if (!Same(number, impl_->number)) {
      if (++impl_->mistakes >= kMistakes) {
        impl_->state = State::kCancelled;
        impl_->guest.reset();
      }
      return false;
    }
    guest = *impl_->guest;
  }
  auto given = admit(guest);
  const std::lock_guard lock(impl_->mutex);
  impl_->given = std::move(given);
  impl_->state = State::kLetIn;
  return true;
}

struct Doorkeeper::Impl {
  std::filesystem::path root;
  ServerAccess server;
  std::unique_ptr<Remote> remote;
  VaultKey key;
  std::string lock_secret;

  // Nobody is let in with a key that somebody removed may have.
  void CheckKey() const {
    if (key.later.empty() || (!key.later.back().empty() && !EndsEarlier(key))) {
      return;
    }
    // Connecting with the passphrase makes a good key.
    throw std::runtime_error(
        Tr("Connect this computer again first, with a code and the "
           "passphrase"));
  }
};

Doorkeeper::Doorkeeper(const std::filesystem::path& root,
                       std::string_view passphrase)
    : impl_(std::make_unique<Impl>()) {
  auto config = LoadConfig(root);
  if (!config || config->server.fingerprint.empty()) {
    throw std::runtime_error(
        Tr("Connect an always-on device first, to have one to share"));
  }
  impl_->root = root;
  impl_->server = config->server;
  impl_->remote = Connect(config->server);
  CatchUp(root, *impl_->remote, config->key);
  impl_->key =
      UnlockVault(*impl_->remote, passphrase,
                  ChangeHash(LastChange(config->key)), &impl_->lock_secret);
  impl_->CheckKey();
}

Doorkeeper::~Doorkeeper() {
  sodium_memzero(impl_->lock_secret.data(), impl_->lock_secret.size());
}

std::string Doorkeeper::Admit(const PairingGuest& guest) {
  // A device may have been removed since the passphrase was typed.
  const auto changes = impl_->remote->Changes();
  while (impl_->key.changes.size() < changes.size()) {
    impl_->key = TakeChange(impl_->key, changes[impl_->key.changes.size()],
                            impl_->lock_secret);
  }
  impl_->CheckKey();
  auto key = impl_->key;
  key.membership = MakeMembership(JoiningKey(impl_->lock_secret), key.vault_id,
                                  {IdOf(guest.public_key), guest.public_key,
                                   guest.receiving, guest.credential});
  auto server = AsOthersReach(impl_->root, impl_->server);
  server.token = NewInvitation();
  server.away = impl_->remote->WhereAway().value_or(Away{});
  impl_->remote->Invite(server.token);
  return Write(server, key);
}

struct PairingVisit::Impl {
  PairingCode code;
  const std::string seed = RandomBytes(32);
  const Self self = FromSeed(seed);
  const std::string credential = Hex(RandomBytes(32));
  std::string claim;
  std::atomic<bool> cancelled = false;
  // Set while the certificate is looked at, in the thread that asks.
  bool stranger = false;

  // One connection for each question, so that none is long.
  std::unique_ptr<httplib::SSLClient> Open() {
    auto client = std::make_unique<httplib::SSLClient>(code.address, code.port);
    client->set_connection_timeout(5);
    client->set_read_timeout(5);
    client->set_write_timeout(5);
    // Runs before anything is sent.
    client->set_server_certificate_verifier([this](SSL* ssl) {
      const auto* certificate = SSL_get0_peer_certificate(ssl);
      stranger = certificate == nullptr || SSL_version(ssl) != TLS1_3_VERSION ||
                 FingerprintOf(certificate).substr(0, kFingerprintBytes) !=
                     code.fingerprint;
      return stranger ? httplib::SSLVerifierResponse::CertificateRejected
                      : httplib::SSLVerifierResponse::CertificateAccepted;
    });
    return client;
  }

  [[noreturn]] void FailToReach() const {
    throw std::runtime_error(
        stranger ? Tr("Another computer answered. Ask for a new code")
                 : Tr("Your computer does not answer. See that both are on the "
                      "same Wi-Fi"));
  }
};

PairingVisit::PairingVisit(PairingCode code) : impl_(new Impl) {
  impl_->code = std::move(code);
}

PairingVisit::~PairingVisit() = default;

void PairingVisit::Cancel() {
  impl_->cancelled = true;
}

std::string PairingVisit::Ask(const std::string& name) {
  const auto body = Json{{"secret", Hex(impl_->code.secret)},
                         {"name", name},
                         {"key", Hex(impl_->self.public_key)},
                         {"receiving", Hex(ReceiverOf(impl_->self).public_key)},
                         {"credential", Hex(Hash(impl_->credential, {}))}}
                        .dump();
  const auto result = impl_->Open()->Post(kPath, body, kJson);
  if (!result) impl_->FailToReach();
  if (result->status != 200) {
    throw std::runtime_error(
        Tr("This code was used or is old. Ask for a new one"));
  }
  const auto json = Json::parse(result->body);
  impl_->claim = json.at("claim").get<std::string>();
  return json.at("number").get<std::string>();
}

std::unique_ptr<Joiner> PairingVisit::Enter(const std::filesystem::path& root) {
  constexpr int most_silent = 5;
  const httplib::Headers headers = {
      {"Authorization", "Bearer " + impl_->claim}};
  for (int silent = 0; !impl_->cancelled;) {
    const auto result = impl_->Open()->Get(kPath, headers);
    if (!result) {
      // The Wi-Fi of a phone may go for a moment.
      if (impl_->stranger || ++silent == most_silent) impl_->FailToReach();
    } else if (result->status == 200) {
      auto [server, key] = Read(result->body);
      const auto member =
          ReadMembership(key.joining, key.vault_id, key.membership);
      if (!member || member->public_key != impl_->self.public_key ||
          member->credential != Hash(impl_->credential, {})) {
        throw std::runtime_error(
            Tr("This code was used or is old. Ask for a new one"));
      }
      auto joiner = std::make_unique<Joiner>(root, std::move(server));
      joiner->EnterWith({std::move(key), impl_->seed, impl_->credential});
      return joiner;
    } else if (result->status != 204) {
      throw std::runtime_error(Tr("The computer did not let this device in"));
    } else {
      silent = 0;
    }
    std::this_thread::sleep_for(kBetweenQuestions);
  }
  throw std::runtime_error(Tr("Cancelled"));
}

}  // namespace mandua::sync
