// The HTTP protocol, both sides:
//   GET/PUT /v1/vault             JSON, binary fields in hex
//   PUT     /v1/vault/lock        the same, in place of one without a lock
//   GET/PUT /v1/keys              changes of key: all of them, or the next one
//   POST    /v1/devices           JSON {id, credential}: joins
//   POST    /v1/invitations       a secret that lets one more device join
//   GET     /v1/objects           JSON [[id, revision], ...]
//   GET     /v1/objects/<id>      sealed bytes, revision in a header
//   PUT     /v1/objects/<id>?base=<revision>
//   The same three requests for /v1/records, which change nothing below
//   GET/PUT /v1/away              how to find it from other networks
//   GET     /v1/changes?since=<revision>  latest revision, once later
// Every request carries the credential of a device. An invitation allows only
// reading the vault and the changes of key, and joining. Answers: 401 to who is
// not known, 403 to a device that was removed, with the change that did it, and
// 412 to what was sealed with an earlier key.
#include "mandua/sync/http.h"

#include <sodium.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mandua/language.h"
#include "mandua/sync/vault.h"

#include "sync/connections.h"
#include "sync/crypto.h"
#include "sync/finder.h"
#include "sync/http_library.h"
#include "sync/reach.h"
#include "sync/tls.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;

constexpr const char* kRevisionHeader = "X-Mandua-Revision";
constexpr const char* kBuildHeader = "X-Mandua-Build";
constexpr const char* kObjectPath = "/v1/objects/([0-9a-f]{64})";
constexpr const char* kRecordPath = "/v1/records/([0-9a-f]{64})";
constexpr const char* kBinary = "application/octet-stream";
constexpr const char* kJson = "application/json";
constexpr const char* kBearer = "Bearer ";
// 256 and 128 bits in hexadecimal.
constexpr std::size_t kCredentialLetters = 64;
constexpr std::size_t kInvitationLetters = 32;

// Less than the minute after which many proxies give up.
constexpr auto kLongestWait = std::chrono::seconds(25);
constexpr int kWaitingDevices = 64;
// Each connection takes a thread, waiting or not.
constexpr std::size_t kThreads = kWaitingDevices + 64;
// Those that wait for a thread; more are closed. Each one takes a file of the
// program, which may have 1024 and needs some to save notes. But a device that
// comes behind many strangers has to fit.
constexpr std::size_t kQueue = 384;
// Leaves threads for those that are known.
constexpr std::size_t kNewcomers = 48;
// An app uses two, and each computer may have a few open. All who come with a
// code count as one.
constexpr std::size_t kEach = 12;
constexpr int kWaitingEach = 6;
// How long it is looked for at home before doing it over the internet.
constexpr auto kLooking = std::chrono::seconds(2);
// And for it to say that it has another address there.
constexpr auto kAnswering = std::chrono::milliseconds(900);

std::string Encode(const VaultRecord& vault) {
  return Json{{"id", vault.id},
              {"salt", Hex(vault.salt)},
              {"operations", vault.operations},
              {"memory", vault.memory},
              {"passphrase", Hex(vault.passphrase_wrap)},
              {"recovery", Hex(vault.recovery_wrap)},
              {"lock", Hex(vault.lock)},
              {"joining", Hex(vault.joining)}}
      .dump();
}

VaultRecord Decode(const std::string& text) {
  const Json json = Json::parse(text);
  if (!json.contains("joining")) {
    throw std::runtime_error(
        Tr("Your always-on device has an earlier version of Mandu'a. Update it "
           "first"));
  }
  return {json.at("id").get<std::string>(),
          Unhex(json.at("salt").get<std::string>()),
          json.at("operations").get<std::uint64_t>(),
          json.at("memory").get<std::uint64_t>(),
          Unhex(json.at("passphrase").get<std::string>()),
          Unhex(json.at("recovery").get<std::string>()),
          Unhex(json.at("lock").get<std::string>()),
          Unhex(json.at("joining").get<std::string>())};
}

std::string Encode(const std::vector<RemoteObject>& objects) {
  Json json = Json::array();
  for (const auto& object : objects) {
    json.push_back({object.id, object.revision});
  }
  return json.dump();
}

std::vector<RemoteObject> DecodeList(const std::string& text) {
  std::vector<RemoteObject> objects;
  for (const auto& entry : Json::parse(text)) {
    objects.push_back(
        {entry.at(0).get<std::string>(), entry.at(1).get<std::int64_t>()});
  }
  return objects;
}

std::int64_t Number(const std::string& text) {
  std::int64_t value = 0;
  const auto* end = text.data() + text.size();
  const auto [stop, error] = std::from_chars(text.data(), end, value);
  if (error != std::errc() || stop != end || value < 0) {
    throw std::runtime_error(Tr("Invalid revision"));
  }
  return value;
}

// Writing to a connection that was just closed must fail, not end the program:
// the encryption library does not ask for that by itself.
void SurviveClosedConnections() {
#ifndef _WIN32
  static std::once_flag once;
  std::call_once(once, [] {
    struct sigaction now = {};
    if (sigaction(SIGPIPE, nullptr, &now) == 0 && now.sa_handler == SIG_DFL) {
      std::signal(SIGPIPE, SIG_IGN);
    }
  });
#endif
}

// The ways to other networks that this program has open. All who need the same
// share it, as connecting takes a while.
class Ways {
 public:
  static Ways& Get() {
    // Never destroyed: who uses it may be another thread, until the end.
    static auto* const ways = new Ways;
    return *ways;
  }

  std::shared_ptr<Reach> Open(const Away& away) {
    const std::lock_guard lock(mutex_);
    auto& place = places_[Name(away)];
    if (!place.way) place.way = Reach::Open(away);
    return place.way;
  }

  // It was not at home a moment ago. It is looked for there again after that.
  bool IsAway(const Away& away) {
    const std::lock_guard lock(mutex_);
    const auto at = places_.find(Name(away));
    return at != places_.end() && at->second.left &&
           std::chrono::steady_clock::now() - *at->second.left < kFor;
  }

  void Left(const Away& away) {
    const std::lock_guard lock(mutex_);
    places_[Name(away)].left = std::chrono::steady_clock::now();
  }

  // At home nobody outside is connected to.
  void Returned(const Away& away) {
    std::shared_ptr<Reach> ending;
    const std::lock_guard lock(mutex_);
    const auto at = places_.find(Name(away));
    if (at == places_.end()) return;
    ending = std::move(at->second.way);
    places_.erase(at);
  }

 private:
  struct Place {
    std::shared_ptr<Reach> way;
    std::optional<std::chrono::steady_clock::time_point> left;
  };

  static constexpr auto kFor = std::chrono::minutes(2);

  static std::string Name(const Away& away) {
    auto name = away.id;
    for (const auto& relay : away.relays) name += ' ' + relay;
    return name;
  }

  std::mutex mutex_;
  std::map<std::string, Place> places_;
};

class HttpRemote : public Remote {
 public:
  HttpRemote(const std::string& origin, std::string prefix,
             const ServerAccess& access)
      : access_(access),
        prefix_(std::move(prefix)),
        // Nothing else says that it is the same one in another network.
        travels_(!access.fingerprint.empty() && !access.away.id.empty() &&
                 !access.away.relays.empty() && AreRelays(access.away.relays) &&
                 Reach::IsPossible()) {
    SurviveClosedConnections();
    home_ = Make(origin);
    if (!home_->is_valid())
      throw std::invalid_argument(Tr("That is not an address"));
    FindPort(origin);
    if (travels_ || port_ != 0) home_->set_connection_timeout(kLooking);
    if (travels_) {
      if (Ways::Get().IsAway(access.away)) static_cast<void>(Leave());
    }
  }

  void Cancel() override {
    cancelled_ = true;
    const std::lock_guard lock(places_);
    home_->stop();
    if (away_) away_->stop();
  }

  std::string FoundAt() override { return found_; }

  std::string BuildThere() override { return build_there_; }

  std::optional<Away> WhereAway() override {
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Get(Prefix() + "/v1/away");
        },
        {200, 404});
    if (response.status == 404) return std::nullopt;
    const auto json = Json::parse(response.body);
    Away away{json.at("id").get<std::string>(),
              json.at("relays").get<std::vector<std::string>>(),
              json.at("chosen").get<bool>()};
    if (!AreRelays(away.relays)) {
      throw std::runtime_error(Tr("What arrived is damaged, and was not used"));
    }
    return away;
  }

  void ChooseRelays(const std::vector<std::string>& relays) override {
    const auto body = Json(relays).dump();
    static_cast<void>(Ask(
        [&](httplib::Client& to) {
          return to.Put(Prefix() + "/v1/away", body, kJson);
        },
        {201}));
  }

  std::optional<VaultRecord> Vault() override {
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Get(Prefix() + "/v1/vault");
        },
        {200, 404});
    if (response.status == 404) return std::nullopt;
    return Decode(response.body);
  }

  bool CreateVault(const VaultRecord& vault) override {
    return Ask(
               [&](httplib::Client& to) {
                 return to.Put(Prefix() + "/v1/vault", Encode(vault), kJson);
               },
               {201, 409})
               .status == 201;
  }

  std::string Challenge() override {
    return Ask(
               [&](httplib::Client& to) {
                 return to.Get(Prefix() + "/v1/vault/joining");
               },
               {200})
        .body;
  }

  bool SetJoining(std::string_view joining, std::string_view proof) override {
    const auto body =
        Json{{"joining", Hex(joining)}, {"proof", Hex(proof)}}.dump();
    return Ask(
               [&](httplib::Client& to) {
                 return to.Put(Prefix() + "/v1/vault/joining", body, kJson);
               },
               {201, 409})
               .status == 201;
  }

  std::vector<std::string> Changes() override {
    return Json::parse(Ask(
                           [&](httplib::Client& to) {
                             return to.Get(Prefix() + "/v1/keys");
                           },
                           {200})
                           .body)
        .get<std::vector<std::string>>();
  }

  bool PutChange(std::string_view change, bool all) override {
    return Ask(
               [&](httplib::Client& to) {
                 return to.Put(Prefix() + (all ? "/v1/keys?all=1" : "/v1/keys"),
                               std::string(change), kJson);
               },
               {201, 409})
               .status == 201;
  }

  std::vector<std::string> Members() override {
    return Json::parse(Ask(
                           [&](httplib::Client& to) {
                             return to.Get(Prefix() + "/v1/devices");
                           },
                           {200})
                           .body)
        .get<std::vector<std::string>>();
  }

  bool Join(std::string_view membership, std::string_view credential) override {
    const auto body =
        Json{{"membership", membership}, {"credential", credential}}.dump();
    return Ask(
               [&](httplib::Client& to) {
                 return to.Post(Prefix() + "/v1/devices", body, kJson);
               },
               {201, 409})
               .status == 201;
  }

  void Invite(std::string_view invitation) override {
    Ask(
        [&](httplib::Client& to) {
          return to.Post(Prefix() + "/v1/invitations", std::string(invitation),
                         "text/plain");
        },
        {201});
  }

  std::vector<RemoteObject> List() override {
    return DecodeList(Ask(
                          [&](httplib::Client& to) {
                            return to.Get(Prefix() + "/v1/objects");
                          },
                          {200})
                          .body);
  }

  std::optional<Blob> Get(std::string_view id) override {
    return GetFrom("/v1/objects/", id);
  }

  std::optional<std::int64_t> ShowAgain(std::string_view id,
                                        std::int64_t base) override {
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Post(Prefix() + "/v1/objects/" + std::string(id) +
                         "?base=" + std::to_string(base));
        },
        {200, 409});
    if (response.status == 409) return std::nullopt;
    return Number(response.get_header_value(kRevisionHeader));
  }

  std::optional<std::vector<RemoteObject>> ListRecords() override {
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Get(Prefix() + "/v1/records");
        },
        {200, 404});
    if (response.status == 404) return std::nullopt;
    return DecodeList(response.body);
  }

  std::optional<Blob> GetRecord(std::string_view id) override {
    return GetFrom("/v1/records/", id);
  }

  std::optional<std::int64_t> PutRecord(std::string_view id, std::int64_t base,
                                        std::string_view data) override {
    return PutInto("/v1/records/", id, base, data);
  }

  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override {
    return PutInto("/v1/objects/", id, base, data);
  }

  std::optional<std::int64_t> WaitForChange(std::int64_t since) override {
    // Closing an app waits for a connection being made.
    if (!travels_) home_->set_connection_timeout(3);
    home_->set_read_timeout(kLongestWait + std::chrono::seconds(15));
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Get(Prefix() +
                        "/v1/changes?since=" + std::to_string(since));
        },
        {200, 404, 503});
    if (response.status != 200) return std::nullopt;
    return Number(response.body);
  }

 private:
  std::unique_ptr<httplib::Client> Make(const std::string& origin) {
    auto client = std::make_unique<httplib::Client>(origin);
    if (!client->is_valid()) return client;
    client->set_bearer_token_auth(access_.token);
    client->set_keep_alive(true);
    // Otherwise small requests wait out the peer's delayed acknowledgement.
    client->set_tcp_nodelay(true);
    client->set_connection_timeout(10);
    client->set_read_timeout(120);
    client->set_write_timeout(120);
    if (!access_.fingerprint.empty()) {
      // Runs before anything is sent, the token included.
      client->set_server_certificate_verifier([this](SSL* ssl) {
        const auto* certificate = SSL_get0_peer_certificate(ssl);
        stranger_ = certificate == nullptr ||
                    FingerprintOf(certificate) != access_.fingerprint;
        return stranger_ ? httplib::SSLVerifierResponse::CertificateRejected
                         : httplib::SSLVerifierResponse::CertificateAccepted;
      });
      return client;
    }
    // The bundled OpenSSL does not know where the system keeps certificates.
    const char* system = "/etc/ssl/certs/ca-certificates.crt";
    if (origin.starts_with("https:") && std::filesystem::exists(system)) {
      client->set_ca_cert_path(system);
    }
    return client;
  }

  // Through a relay there is no address before the one of the server.
  [[nodiscard]] std::string Prefix() const {
    return away_ ? std::string() : prefix_;
  }

  // Gets the port if the address is a number of a local network, which a router
  // may change. Without a fingerprint nothing says that it is the same one.
  void FindPort(const std::string& origin) {
    constexpr std::string_view https = "https://";
    const auto colon = origin.rfind(':');
    if (access_.fingerprint.empty() || !origin.starts_with(https) ||
        colon < https.size()) {
      return;
    }
    const auto address =
        LocalAddress(origin.substr(https.size(), colon - https.size()));
    // This computer does not move.
    if (!address || address->front() == '\x7f') return;
    std::from_chars(origin.data() + colon + 1, origin.data() + origin.size(),
                    port_);
    origin_ = origin;
  }

  // Looks once whether it has another address in this network, and goes there.
  bool Moved() {
    if (port_ == 0 || cancelled_) return false;
    const int port = std::exchange(port_, 0);
    const auto address = FindAtHome(access_.fingerprint, port, kAnswering);
    if (!address) return false;
    const auto origin = "https://" + *address + ":" + std::to_string(port);
    if (origin == origin_) return false;
    auto client = Make(origin);
    client->set_connection_timeout(kLooking);
    client->set_read_timeout(kLongestWait + std::chrono::seconds(15));
    const std::lock_guard lock(places_);
    home_ = std::move(client);
    found_ = origin + prefix_;
    return !cancelled_;
  }

  // Goes on from another network. False if it cannot.
  bool Leave() {
    try {
      way_ = Ways::Get().Open(access_.away);
      auto client = Make("https://127.0.0.1:" + std::to_string(way_->Port()));
      client->set_read_timeout(kLongestWait + std::chrono::seconds(15));
      const std::lock_guard lock(places_);
      away_ = std::move(client);
      // It may have been cancelled before there was this one to stop.
      return !cancelled_;
    } catch (const std::exception&) {
      // The network is not ready, or there are no more files to open.
      return false;
    }
  }

  // Whether nobody was found at home, or somebody else: in another network the
  // same address may be of anybody. What was sent is not asked again, as it may
  // have arrived.
  [[nodiscard]] bool NobodyHome(const httplib::Result& result) const {
    using httplib::Error;
    return !result && (stranger_ || result.error() == Error::Connection ||
                       result.error() == Error::ConnectionTimeout ||
                       result.error() == Error::SSLConnection);
  }

  template <typename Request>
  httplib::Response Ask(const Request& request,
                        std::initializer_list<int> expected) {
    const auto send = [&] {
      if (cancelled_)
        throw std::runtime_error(Tr("Synchronization was cancelled"));
#ifdef _WIN32
      request_cancelled = &cancelled_;
#endif
      stranger_ = false;
      return request(away_ ? *away_ : *home_);
    };
    auto result = send();
    if (!away_ && NobodyHome(result) && Moved()) result = send();
    if (travels_ && !away_ && NobodyHome(result) && !cancelled_) {
      if (Leave()) {
        result = send();
        if (result) Ways::Get().Left(access_.away);
      }
    } else if (travels_ && !away_ && result) {
      Ways::Get().Returned(access_.away);
    }
    return Check(result, expected);
  }

  std::optional<Blob> GetFrom(const char* place, std::string_view id) {
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Get(Prefix() + place + std::string(id));
        },
        {200, 404});
    if (response.status == 404) return std::nullopt;
    return Blob{Number(response.get_header_value(kRevisionHeader)),
                response.body};
  }

  std::optional<std::int64_t> PutInto(const char* place, std::string_view id,
                                      std::int64_t base,
                                      std::string_view data) {
    const auto response = Ask(
        [&](httplib::Client& to) {
          return to.Put(Prefix() + place + std::string(id) +
                            "?base=" + std::to_string(base),
                        data.data(), data.size(), kBinary);
        },
        {200, 409});
    if (response.status == 409) return std::nullopt;
    return Number(response.get_header_value(kRevisionHeader));
  }

  httplib::Response Check(const httplib::Result& result,
                          std::initializer_list<int> expected) {
#ifdef _WIN32
    request_cancelled = nullptr;
#endif
    if (!result && stranger_) {
      throw Stranger(
          Tr("Another device answers at this address. If yours was installed "
             "anew, connect it again with its new code"));
    }
    // It did answer: whoever is there may not be who it should.
    if (result.error() == httplib::Error::SSLServerVerification ||
        result.error() == httplib::Error::SSLServerHostnameVerification) {
      throw std::runtime_error(
          Tr("The certificate of your always-on device is not trusted, so "
             "nothing was sent. Connect with a code from it instead"));
    }
    if (!result) {
      // The words of the library go apart, for whoever looks for them.
      throw Unreachable(Tr("Cannot reach your always-on device"),
                        httplib::to_string(result.error()));
    }
    for (const int status : expected) {
      if (result->status == status) {
        if (result->has_header(kBuildHeader)) {
          build_there_ = result->get_header_value(kBuildHeader);
        }
        return *result;
      }
    }
    if (result->status == 401) {
      throw Refused(Tr(
          "Your always-on device does not know this one. A code connects one "
          "device and lasts a day: connect again with a new one"));
    }
    if (result->status == 403) {
      throw Removed(Tr("This device was removed. Its notes are still here. To "
                       "synchronize again, connect it with a new code"),
                    result->body);
    }
    if (result->status == 426) {
      throw Outdated(
          Tr("After this update, your passphrase is needed once to go on "
             "synchronizing"));
    }
    if (result->status == 412) {
      throw KeysChanged(Tr("A device was removed; synchronize again"));
    }
    throw std::runtime_error(
        Tr("Your always-on device answered {0}", result->status));
  }

  const ServerAccess access_;
  const std::string prefix_;
  // What it was told, and where it is now if that is another place.
  std::string origin_;
  std::string found_;
  // To look for it once; 0 if there is nothing to look for.
  int port_ = 0;
  // Whether it can be reached from other networks.
  const bool travels_;
  // Held to change a place or to stop both, which another thread does.
  std::mutex places_;
  std::unique_ptr<httplib::Client> home_;
  // Only once it was needed. Before the client, which goes through it.
  std::shared_ptr<Reach> way_;
  std::unique_ptr<httplib::Client> away_;
  std::atomic<bool> cancelled_{false};
  std::string build_there_;
  // Whether the last connection met a key other than the server's.
  bool stranger_ = false;
};

bool IsLoopback(std::string_view host) {
  return host == "localhost" || host == "[::1]" ||
         (host.starts_with("127.") &&
          host.find_first_not_of("0123456789.") == std::string_view::npos);
}

}  // namespace

struct HttpServer::Impl {
  std::mutex mutex;
  std::condition_variable changed;
  // Latest revision; every change goes through this server.
  std::int64_t latest = 0;
  int waiting = 0;
  bool stopping = false;
  std::map<std::string, int> waiting_by;
  Connections connections{kNewcomers, kEach};
  // Held from looking at who asks until it is done, so that nothing is done for
  // a device after it was removed.
  std::mutex doing;
  // What it is found by from other networks; empty if it cannot be.
  std::string secret;
  // Where it listens.
  std::string address;
  // Those to use, or none.
  std::vector<std::string> relays;
  // Whether they changed since they are in use.
  bool moved = true;
  // What devices are told about this program; may be empty.
  std::string build;
  // Keeps the way open, as opening and ending it may take a second.
  std::thread traveller;
  // Of the certificate; empty without one.
  std::string fingerprint;
  int port = 0;
  // Whether others can reach it.
  bool open = false;
  // Nobody may find it while this is there; empty if they may.
  std::filesystem::path waiting_file;
  // Answers in the local network, if it was asked to.
  bool announces = false;
  std::unique_ptr<Beacon> beacon;

  void Travel();
  void BeginToBeFound();
  void Used();

  // Last, as it ends its connections when it goes.
  std::unique_ptr<httplib::Server> server;
};

namespace {

// The same as long as it has the same certificate. Empty if this installation
// cannot be found.
std::string SecretToBeFound(const Identity& identity) {
  if (!Reach::IsPossible()) return {};
  return Hash("mandua away 1", Hash(identity.key, {}));
}

Away AwayOf(ServerStore& storage, const std::string& secret) {
  const auto relays = storage.Relays();
  return {Reach::IdOf(secret), relays.value_or(std::vector<std::string>()),
          relays.has_value()};
}

}  // namespace

Away WayTo(ServerStore& storage, const Identity& identity) {
  const auto secret = SecretToBeFound(identity);
  return secret.empty() ? Away{} : AwayOf(storage, secret);
}

void HttpServer::Impl::BeginToBeFound() {
  if (announces && open && !fingerprint.empty()) {
    beacon = std::make_unique<Beacon>(fingerprint, port);
  }
  if (!secret.empty() && !traveller.joinable()) {
    traveller = std::thread([this] {
      Travel();
    });
  }
}

// A device is about to write something. The caller holds `doing`.
void HttpServer::Impl::Used() {
  if (waiting_file.empty()) return;
  std::filesystem::remove(waiting_file);
  waiting_file.clear();
  BeginToBeFound();
}

// Lets others find this one while there are relays.
void HttpServer::Impl::Travel() {
  constexpr auto answer = std::chrono::milliseconds(500);
  constexpr auto again = std::chrono::minutes(1);
  std::unique_ptr<Reach> reach;
  std::unique_lock lock(mutex);
  while (!stopping) {
    if (!moved) {
      changed.wait(lock, [this] {
        return stopping || moved;
      });
      if (stopping) break;
      // Who asked for it may come this way, and waits for the answer.
      changed.wait_for(lock, answer, [this] {
        return stopping;
      });
      if (stopping) break;
    }
    moved = false;
    const auto now = relays;
    lock.unlock();
    reach.reset();
    bool failed = false;
    try {
      if (!now.empty()) reach = Reach::Serve(secret, now, address);
    } catch (const std::exception&) {
      // As when the computer starts and has no network yet.
      failed = true;
    }
    lock.lock();
    if (!failed) continue;
    changed.wait_for(lock, again, [this] {
      return stopping || moved;
    });
    moved = true;
  }
  lock.unlock();
}

HttpServer::HttpServer(ServerStore& storage, const Identity& identity)
    : impl_(std::make_unique<Impl>()) {
  impl_->secret = SecretToBeFound(identity);
  impl_->fingerprint = Fingerprint(identity);
  impl_->server = std::make_unique<httplib::SSLServer>([this, &identity](
                                                           SSL_CTX& context) {
    impl_->connections.Watch(context);
    return SSL_CTX_set_min_proto_version(&context, TLS1_3_VERSION) == 1 &&
           SSL_CTX_use_certificate(
               &context, ReadCertificate(identity.certificate).get()) == 1 &&
           SSL_CTX_use_PrivateKey(&context, ReadKey(identity.key).get()) == 1;
  });
  if (!impl_->server->is_valid()) {
    throw std::runtime_error(
        Tr("The certificate of your always-on device cannot be used"));
  }
  Prepare(storage, {});
}

HttpServer::HttpServer(ServerStore& storage, const std::string& token)
    : impl_(std::make_unique<Impl>()) {
  if (token.size() < 16) {
    throw std::invalid_argument(Tr("The token needs at least 16 characters"));
  }
  impl_->server = std::make_unique<httplib::Server>();
  Prepare(storage, token);
}

void HttpServer::TellBuild(std::string stamp) {
  impl_->build = std::move(stamp);
}

void HttpServer::Prepare(ServerStore& storage, const std::string& token) {
  auto& server = *impl_->server;
  server.set_payload_max_length(kMaxObjectBytes);
  server.set_tcp_nodelay(true);
  server.set_keep_alive_max_count(100000);
  server.new_task_queue = [] {
    return new httplib::ThreadPool(kThreads, kQueue);
  };
  impl_->relays = storage.Relays().value_or(std::vector<std::string>());
  for (const auto& object : storage.List()) {
    impl_->latest = std::max(impl_->latest, object.revision);
  }
  // Whoever has the token of a server without encryption may always join.
  const std::string open = token.empty() ? "" : Hash(token, {});
  const auto secret_of = [](const httplib::Request& request) {
    const auto header = request.get_header_value("Authorization");
    return header.starts_with(kBearer)
               ? header.substr(std::string_view(kBearer).size())
               : std::string();
  };
  const auto is_open = [open](const std::string& secret) {
    const auto given = Hash(secret, {});
    return !open.empty() &&
           sodium_memcmp(given.data(), open.data(), open.size()) == 0;
  };
  // Whether somebody may ask for something; otherwise it is answered.
  const auto may = [this, &storage, secret_of, is_open](
                       const httplib::Request& request,
                       httplib::Response& response) {
    using Guest = ServerStore::Guest;
    const auto secret = secret_of(request);
    const auto known = is_open(secret) ? ServerStore::Known{Guest::kInvited}
                                       : storage.Recognize(secret);
    if (known.guest != Guest::kNobody) {
      impl_->connections.Know(
          request.ssl, known.guest == Guest::kInvited ? std::string() : secret);
    }
    // What is needed to give the passphrase, and to show that it was.
    const bool joining =
        (request.method == "GET" &&
         (request.path == "/v1/vault" || request.path == "/v1/keys" ||
          request.path == "/v1/vault/joining")) ||
        (request.method == "PUT" && (request.path == "/v1/vault" ||
                                     request.path == "/v1/vault/joining")) ||
        (request.method == "POST" && request.path == "/v1/devices");
    if (known.guest == Guest::kDevice ||
        ((known.guest == Guest::kInvited || known.guest == Guest::kOutdated) &&
         joining)) {
      return true;
    }
    if (known.guest == Guest::kOutdated) {
      response.set_header("Connection", "close");
      response.status = 426;
      return false;
    }
    // What it sent was not read, and would be taken for its next request.
    response.set_header("Connection", "close");
    response.status = 401;
    if (known.guest == Guest::kRemoved) {
      response.status = 403;
      response.set_content(known.change, kJson);
    }
    return false;
  };
  // Before the body of a request is read, and again once it was, which may be
  // much later.
  server.set_pre_routing_handler([may](const httplib::Request& request,
                                       httplib::Response& response) {
    return may(request, response) ? httplib::Server::HandlerResponse::Unhandled
                                  : httplib::Server::HandlerResponse::Handled;
  });
  const auto guarded = [this, may](auto work) {
    return [this, may, work](const httplib::Request& request,
                             httplib::Response& response) {
      const std::lock_guard lock(impl_->doing);
      if (!may(request, response)) return;
      if (!impl_->build.empty()) {
        response.set_header(kBuildHeader, impl_->build);
      }
      if (request.method != "GET") impl_->Used();
      work(request, response);
    };
  };
  server.set_exception_handler([](const httplib::Request&,
                                  httplib::Response& response,
                                  const std::exception_ptr& failure) {
    try {
      std::rethrow_exception(failure);
    } catch (const KeysChanged&) {
      response.status = 412;
    } catch (const std::invalid_argument&) {
      response.status = 400;
    } catch (...) {
      response.status = 500;
    }
  });
  server.Post(
      "/v1/devices",
      guarded([&storage, secret_of, is_open](const httplib::Request& request,
                                             httplib::Response& response) {
        const auto json = Json::parse(request.body);
        const auto membership = json.at("membership").get<std::string>();
        const auto credential = json.at("credential").get<std::string>();
        const auto secret = secret_of(request);
        if (credential.size() < kCredentialLetters) {
          response.status = 400;
          return;
        }
        using Guest = ServerStore::Guest;
        const auto guest = storage.Recognize(secret).guest;
        const bool in = guest == Guest::kDevice || guest == Guest::kOutdated;
        const auto joined =
            in || is_open(secret)
                ? std::optional(storage.Join(membership, credential))
                : storage.Redeem(secret, membership, credential);
        response.status = !joined ? 401 : *joined ? 201 : 409;
      }));
  server.Get("/v1/devices",
             guarded([&storage](const auto&, httplib::Response& response) {
               response.set_content(Json(storage.Members()).dump(), kJson);
             }));
  server.Post("/v1/invitations",
              guarded([&storage](const httplib::Request& request,
                                 httplib::Response& response) {
                if (request.body.size() < kInvitationLetters) {
                  response.status = 400;
                  return;
                }
                storage.Invite(request.body);
                response.status = 201;
              }));
  server.Get("/v1/keys",
             guarded([&storage](const auto&, httplib::Response& response) {
               response.set_content(Json(storage.Changes()).dump(), kJson);
             }));
  server.Put(
      "/v1/keys", guarded([this, &storage](const httplib::Request& request,
                                           httplib::Response& response) {
        if (!storage.PutChange(request.body, request.has_param("all"))) {
          response.status = 409;
          return;
        }
        response.status = 201;
        // Whoever is out has nothing more to do here.
        for (const auto& who : impl_->connections.Who()) {
          if (storage.Recognize(who).guest != ServerStore::Guest::kDevice) {
            impl_->connections.Close(who);
          }
        }
      }));
  server.Get("/v1/away", guarded([this, &storage](const auto&,
                                                  httplib::Response& response) {
               if (impl_->secret.empty()) {
                 response.status = 404;
                 return;
               }
               const auto away = AwayOf(storage, impl_->secret);
               response.set_content(Json{{"id", away.id},
                                         {"relays", away.relays},
                                         {"chosen", away.chosen}}
                                        .dump(),
                                    kJson);
             }));
  server.Put(
      "/v1/away", guarded([this, &storage](const httplib::Request& request,
                                           httplib::Response& response) {
        if (impl_->secret.empty()) {
          response.status = 404;
          return;
        }
        auto relays = Json::parse(request.body).get<std::vector<std::string>>();
        storage.KeepRelays(relays);
        {
          const std::lock_guard lock(impl_->mutex);
          impl_->relays = std::move(relays);
          impl_->moved = true;
        }
        impl_->changed.notify_all();
        response.status = 201;
      }));
  server.Get("/v1/vault/joining",
             guarded([&storage](const auto&, httplib::Response& response) {
               response.set_content(storage.Challenge(), kBinary);
             }));
  server.Put(
      "/v1/vault/joining", guarded([&storage](const httplib::Request& request,
                                              httplib::Response& response) {
        const auto json = Json::parse(request.body);
        response.status =
            storage.SetJoining(Unhex(json.at("joining").get<std::string>()),
                               Unhex(json.at("proof").get<std::string>()))
                ? 201
                : 409;
      }));
  server.Get("/v1/vault",
             guarded([&storage](const auto&, httplib::Response& response) {
               if (const auto vault = storage.Vault()) {
                 response.set_content(Encode(*vault), kJson);
               } else {
                 response.status = 404;
               }
             }));
  server.Put("/v1/vault", guarded([&storage](const httplib::Request& request,
                                             httplib::Response& response) {
               response.status =
                   storage.CreateVault(Decode(request.body)) ? 201 : 409;
             }));
  server.Get("/v1/objects",
             guarded([&storage](const auto&, httplib::Response& response) {
               response.set_content(Encode(storage.List()), kJson);
             }));
  server.Get("/v1/records",
             guarded([&storage](const auto&, httplib::Response& response) {
               if (const auto records = storage.ListRecords()) {
                 response.set_content(Encode(*records), kJson);
               } else {
                 response.status = 404;
               }
             }));
  const auto answer = [](const std::optional<Blob>& blob,
                         httplib::Response& response) {
    if (blob) {
      response.set_header(kRevisionHeader, std::to_string(blob->revision));
      response.set_content(blob->data, kBinary);
    } else {
      response.status = 404;
    }
  };
  server.Get(kObjectPath,
             guarded([&storage, answer](const httplib::Request& request,
                                        httplib::Response& response) {
               answer(storage.Get(request.matches[1].str()), response);
             }));
  server.Get(kRecordPath,
             guarded([&storage, answer](const httplib::Request& request,
                                        httplib::Response& response) {
               answer(storage.GetRecord(request.matches[1].str()), response);
             }));
  server.Put(kRecordPath, guarded([&storage](const httplib::Request& request,
                                             httplib::Response& response) {
               if (request.body.size() > kMaxRecordBytes) {
                 response.status = 413;
                 return;
               }
               const auto revision = storage.PutRecord(
                   request.matches[1].str(),
                   Number(request.get_param_value("base")), request.body);
               if (revision) {
                 response.set_header(kRevisionHeader,
                                     std::to_string(*revision));
               } else {
                 response.status = 409;
               }
             }));
  server.Get("/v1/changes", [impl = impl_.get(), secret_of, may](
                                const httplib::Request& request,
                                httplib::Response& response) {
    const std::int64_t since = Number(request.get_param_value("since"));
    std::unique_lock lock(impl->mutex);
    const auto who = secret_of(request);
    if (impl->waiting >= kWaitingDevices ||
        impl->waiting_by[who] >= kWaitingEach) {
      response.status = 503;
      return;
    }
    ++impl->waiting;
    ++impl->waiting_by[who];
    impl->changed.wait_for(lock, kLongestWait, [&] {
      return impl->stopping || impl->latest > since;
    });
    --impl->waiting;
    if (--impl->waiting_by[who] == 0) impl->waiting_by.erase(who);
    const auto latest = impl->latest;
    lock.unlock();
    if (!may(request, response)) return;
    response.set_header("Cache-Control", "no-store");
    response.set_content(std::to_string(latest), "text/plain");
  });
  server.Put(
      kObjectPath,
      guarded([&storage, impl = impl_.get()](const httplib::Request& request,
                                             httplib::Response& response) {
        const auto revision =
            storage.Put(request.matches[1].str(),
                        Number(request.get_param_value("base")), request.body);
        if (revision) {
          response.set_header(kRevisionHeader, std::to_string(*revision));
          const std::lock_guard lock(impl->mutex);
          impl->latest = std::max(impl->latest, *revision);
          impl->changed.notify_all();
        } else {
          response.status = 409;
        }
      }));
  server.Post(
      kObjectPath,
      guarded([&storage, impl = impl_.get()](const httplib::Request& request,
                                             httplib::Response& response) {
        const auto revision = storage.ShowAgain(
            request.matches[1].str(), Number(request.get_param_value("base")));
        if (!revision) {
          response.status = 409;
          return;
        }
        response.set_header(kRevisionHeader, std::to_string(*revision));
        const std::lock_guard lock(impl->mutex);
        impl->latest = std::max(impl->latest, *revision);
        impl->changed.notify_all();
      }));
}

HttpServer::~HttpServer() {
  Stop();
  const std::lock_guard lock(impl_->doing);
  if (impl_->traveller.joinable()) impl_->traveller.join();
}

int HttpServer::Bind(const std::string& host, int port) {
  // The library would share the port with another server, and each device would
  // reach now one and now the other.
  impl_->server->set_socket_options([](auto socket) {
#ifdef _WIN32
    // Here a port is free as soon as its server ends.
    static_cast<void>(socket);
#else
    // Free after a restart, even if connections of before are still closing.
    const int yes = 1;
    setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
#endif
  });
  if (port == 0) {
    port = impl_->server->bind_to_any_port(host);
  } else if (!impl_->server->bind_to_port(host, port)) {
    port = -1;
  }
  if (port < 0) throw std::runtime_error(Tr("Cannot listen on {0}", host));
  // One that listens everywhere does it here too.
  const bool all = host == "0.0.0.0" || host == "::" || host.empty();
  const bool six = host.find(':') != std::string::npos;
  impl_->address = (all   ? "127.0.0.1"
                    : six ? "[" + host + "]"
                          : host) +
                   ":" + std::to_string(port);
  impl_->port = port;
  impl_->open = !IsLoopback(six ? "[" + host + "]" : host);
  return port;
}

void HttpServer::LetItBeFound(const std::filesystem::path& waiting) {
  impl_->announces = true;
  if (std::filesystem::exists(waiting)) {
    impl_->waiting_file = waiting;
  }
}

void HttpServer::Serve() {
  {
    const std::lock_guard lock(impl_->doing);
    if (impl_->waiting_file.empty()) impl_->BeginToBeFound();
  }
  impl_->server->listen_after_bind();
}

void HttpServer::Stop() {
  {
    const std::lock_guard lock(impl_->mutex);
    impl_->stopping = true;
  }
  impl_->changed.notify_all();
  impl_->server->stop();
  // It would otherwise wait for those that are open and say nothing.
  impl_->connections.CloseAll();
}

void HttpServer::WaitUntilReady() {
  impl_->server->wait_until_ready();
}

std::unique_ptr<Remote> Connect(const ServerAccess& access) {
  const std::string& url = access.url;
  const auto scheme_end = url.find("://");
  const std::string scheme = url.substr(0, scheme_end);
  if (scheme_end == std::string::npos ||
      (scheme != "http" && scheme != "https") ||
      url.find_first_of("@?# ") != std::string::npos) {
    throw std::invalid_argument(
        Tr("The address must begin with http:// or https://"));
  }
  const auto start = scheme_end + 3;
  const auto slash = url.find('/', start);
  const std::string origin = url.substr(0, slash);
  std::string prefix =
      slash == std::string::npos ? std::string() : url.substr(slash);
  while (prefix.ends_with('/')) prefix.pop_back();
  const std::string authority = origin.substr(start);
  const std::string host = authority.starts_with('[')
                               ? authority.substr(0, authority.find(']') + 1)
                               : authority.substr(0, authority.find(':'));
  if (host.empty())
    throw std::invalid_argument(Tr("The address does not name a device"));
  if (scheme == "http" && !access.allow_http && !IsLoopback(host)) {
    throw std::invalid_argument(
        Tr("Plain HTTP would expose the token; use https:// or --allow-http"));
  }
  return std::make_unique<HttpRemote>(origin, std::move(prefix), access);
}

}  // namespace mandua::sync
