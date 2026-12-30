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
//   GET     /v1/changes?since=<revision>  latest revision, once later
// Every request carries the credential of a device. An invitation allows only
// reading the vault and the changes of key, and joining. Answers: 401 to who is
// not known, 403 to a device that was removed, with the change that did it, and
// 412 to what was sealed with an earlier key.
#include "mandua/sync/http.h"

#ifdef _WIN32
// Its way to look up names with a time limit confuses two kinds of addresses.
#undef CPPHTTPLIB_USE_NON_BLOCKING_GETADDRINFO

#include <winsock2.h>

#include <algorithm>
#include <atomic>

// Whether the request of this thread was cancelled, while there is one.
thread_local const std::atomic<bool>* request_cancelled = nullptr;

// Waits like WSAPoll, but not for a request that was cancelled: on Windows,
// closing the connection from another thread does not end the wait, and the app
// could not close.
inline int PollUntilCancelled(WSAPOLLFD* sockets, ULONG count, int timeout) {
  constexpr int kSlice = 50;
  if (request_cancelled == nullptr) return WSAPoll(sockets, count, timeout);
  // A negative limit is none.
  for (int left = timeout; !*request_cancelled;) {
    const int slice = left < 0 ? kSlice : std::min(left, kSlice);
    const int ready = WSAPoll(sockets, count, slice);
    if (ready != 0) return ready;
    if (left >= 0 && (left -= slice) == 0) return 0;
  }
  WSASetLastError(WSAECONNABORTED);
  return SOCKET_ERROR;
}
// The library, which is only included here, waits with this.
#define WSAPoll PollUntilCancelled
#endif
#include <httplib.h>
#ifdef _WIN32
#undef WSAPoll
#endif
#include <sodium.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <filesystem>
#include <mutex>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "mandua/language.h"
#include "mandua/sync/vault.h"

#include "sync/crypto.h"
#include "sync/tls.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;

constexpr const char* kRevisionHeader = "X-Mandua-Revision";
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
constexpr std::size_t kThreads = kWaitingDevices + 32;

std::string Encode(const VaultRecord& vault) {
  return Json{{"id", vault.id},
              {"salt", Hex(vault.salt)},
              {"operations", vault.operations},
              {"memory", vault.memory},
              {"passphrase", Hex(vault.passphrase_wrap)},
              {"recovery", Hex(vault.recovery_wrap)},
              {"lock", Hex(vault.lock)}}
      .dump();
}

VaultRecord Decode(const std::string& text) {
  const Json json = Json::parse(text);
  return {json.at("id").get<std::string>(),
          Unhex(json.at("salt").get<std::string>()),
          json.at("operations").get<std::uint64_t>(),
          json.at("memory").get<std::uint64_t>(),
          Unhex(json.at("passphrase").get<std::string>()),
          Unhex(json.at("recovery").get<std::string>()),
          Unhex(json.value("lock", ""))};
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

class HttpRemote : public Remote {
 public:
  HttpRemote(const std::string& origin, std::string prefix,
             const std::string& token, std::string fingerprint)
      : client_(origin), prefix_(std::move(prefix)) {
    if (!client_.is_valid())
      throw std::invalid_argument(Tr("Invalid server URL"));
    SurviveClosedConnections();
    client_.set_bearer_token_auth(token);
    client_.set_keep_alive(true);
    // Otherwise small requests wait out the peer's delayed acknowledgement.
    client_.set_tcp_nodelay(true);
    client_.set_connection_timeout(10);
    client_.set_read_timeout(120);
    client_.set_write_timeout(120);
    if (!fingerprint.empty()) {
      // Runs before anything is sent, the token included.
      client_.set_server_certificate_verifier(
          [this, fingerprint = std::move(fingerprint)](SSL* ssl) {
            const auto* certificate = SSL_get0_peer_certificate(ssl);
            stranger_ = certificate == nullptr ||
                        FingerprintOf(certificate) != fingerprint;
            return stranger_
                       ? httplib::SSLVerifierResponse::CertificateRejected
                       : httplib::SSLVerifierResponse::CertificateAccepted;
          });
      return;
    }
    // The bundled OpenSSL does not know where the system keeps certificates.
    const char* system = "/etc/ssl/certs/ca-certificates.crt";
    if (origin.starts_with("https:") && std::filesystem::exists(system)) {
      client_.set_ca_cert_path(system);
    }
  }

  void Cancel() override {
    cancelled_ = true;
    client_.stop();
  }

  std::optional<VaultRecord> Vault() override {
    const auto response = Check(Ready().Get(prefix_ + "/v1/vault"), {200, 404});
    if (response.status == 404) return std::nullopt;
    return Decode(response.body);
  }

  bool CreateVault(const VaultRecord& vault) override {
    return Check(Ready().Put(prefix_ + "/v1/vault", Encode(vault), kJson),
                 {201, 409})
               .status == 201;
  }

  bool RenewVault(const VaultRecord& vault) override {
    return Check(Ready().Put(prefix_ + "/v1/vault/lock", Encode(vault), kJson),
                 {201, 409})
               .status == 201;
  }

  std::vector<std::string> Changes() override {
    return Json::parse(Check(Ready().Get(prefix_ + "/v1/keys"), {200}).body)
        .get<std::vector<std::string>>();
  }

  bool PutChange(std::string_view change) override {
    return Check(Ready().Put(prefix_ + "/v1/keys", std::string(change), kJson),
                 {201, 409})
               .status == 201;
  }

  bool Join(std::string_view id, std::string_view credential) override {
    const auto body = Json{{"id", id}, {"credential", credential}}.dump();
    return Check(Ready().Post(prefix_ + "/v1/devices", body, kJson), {201, 409})
               .status == 201;
  }

  void Invite(std::string_view invitation) override {
    Check(Ready().Post(prefix_ + "/v1/invitations", std::string(invitation),
                       "text/plain"),
          {201});
  }

  std::vector<RemoteObject> List() override {
    return DecodeList(Check(Ready().Get(prefix_ + "/v1/objects"), {200}).body);
  }

  std::optional<Blob> Get(std::string_view id) override {
    return GetFrom("/v1/objects/", id);
  }

  std::optional<std::vector<RemoteObject>> ListRecords() override {
    const auto response =
        Check(Ready().Get(prefix_ + "/v1/records"), {200, 404});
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
    client_.set_connection_timeout(3);
    client_.set_read_timeout(kLongestWait + std::chrono::seconds(15));
    const auto response = Check(
        Ready().Get(prefix_ + "/v1/changes?since=" + std::to_string(since)),
        {200, 404, 503});
    if (response.status != 200) return std::nullopt;
    return Number(response.body);
  }

 private:
  httplib::Client& Ready() {
    if (cancelled_)
      throw std::runtime_error(Tr("Synchronization was cancelled"));
#ifdef _WIN32
    request_cancelled = &cancelled_;
#endif
    return client_;
  }

  std::optional<Blob> GetFrom(const char* place, std::string_view id) {
    const auto response =
        Check(Ready().Get(prefix_ + place + std::string(id)), {200, 404});
    if (response.status == 404) return std::nullopt;
    return Blob{Number(response.get_header_value(kRevisionHeader)),
                response.body};
  }

  std::optional<std::int64_t> PutInto(const char* place, std::string_view id,
                                      std::int64_t base,
                                      std::string_view data) {
    const auto response = Check(Ready().Put(prefix_ + place + std::string(id) +
                                                "?base=" + std::to_string(base),
                                            data.data(), data.size(), kBinary),
                                {200, 409});
    if (response.status == 409) return std::nullopt;
    return Number(response.get_header_value(kRevisionHeader));
  }

  httplib::Response Check(const httplib::Result& result,
                          std::initializer_list<int> expected) const {
#ifdef _WIN32
    request_cancelled = nullptr;
#endif
    if (!result && stranger_) {
      throw std::runtime_error(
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
      if (result->status == status) return *result;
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
    if (result->status == 412) {
      throw KeysChanged(Tr("A device was removed; synchronize again"));
    }
    throw std::runtime_error(Tr("The server answered {0}", result->status));
  }

  httplib::Client client_;
  std::string prefix_;
  std::atomic<bool> cancelled_{false};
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
  std::unique_ptr<httplib::Server> server;
  std::mutex mutex;
  std::condition_variable changed;
  // Latest revision; every change goes through this server.
  std::int64_t latest = 0;
  int waiting = 0;
  bool stopping = false;
};

HttpServer::HttpServer(ServerStore& storage, const Identity& identity)
    : impl_(std::make_unique<Impl>()) {
  impl_->server = std::make_unique<httplib::SSLServer>([&identity](
                                                           SSL_CTX& context) {
    return SSL_CTX_set_min_proto_version(&context, TLS1_3_VERSION) == 1 &&
           SSL_CTX_use_certificate(
               &context, ReadCertificate(identity.certificate).get()) == 1 &&
           SSL_CTX_use_PrivateKey(&context, ReadKey(identity.key).get()) == 1;
  });
  if (!impl_->server->is_valid()) {
    throw std::runtime_error(Tr("The server's certificate cannot be used"));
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

void HttpServer::Prepare(ServerStore& storage, const std::string& token) {
  auto& server = *impl_->server;
  server.set_payload_max_length(kMaxObjectBytes);
  server.set_tcp_nodelay(true);
  server.set_keep_alive_max_count(100000);
  server.new_task_queue = [] {
    return new httplib::ThreadPool(kThreads);
  };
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
  // Runs before the body of a request is read.
  server.set_pre_routing_handler(
      [&storage, secret_of, is_open](const httplib::Request& request,
                                     httplib::Response& response) {
        using Guest = ServerStore::Guest;
        const auto secret = secret_of(request);
        const auto known = is_open(secret) ? ServerStore::Known{Guest::kInvited}
                                           : storage.Recognize(secret);
        const bool joining =
            (request.method == "GET" &&
             (request.path == "/v1/vault" || request.path == "/v1/keys")) ||
            (request.method == "POST" && request.path == "/v1/devices");
        if (known.guest == Guest::kDevice ||
            (known.guest == Guest::kInvited && joining)) {
          return httplib::Server::HandlerResponse::Unhandled;
        }
        response.status = 401;
        if (known.guest == Guest::kRemoved) {
          response.status = 403;
          response.set_content(known.change, kJson);
        }
        return httplib::Server::HandlerResponse::Handled;
      });
  server.set_exception_handler([](const httplib::Request&,
                                  httplib::Response& response,
                                  const std::exception_ptr& failure) {
    try {
      std::rethrow_exception(failure);
    } catch (const KeysChanged&) {
      response.status = 412;
    } catch (...) {
      response.status = 500;
    }
  });
  server.Post("/v1/devices", [&storage, secret_of, is_open](
                                 const httplib::Request& request,
                                 httplib::Response& response) {
    const auto json = Json::parse(request.body);
    const auto id = json.at("id").get<std::string>();
    const auto credential = json.at("credential").get<std::string>();
    const auto secret = secret_of(request);
    if (storage.Recognize(secret).guest == ServerStore::Guest::kDevice) {
      response.status = storage.Join(id, secret) ? 201 : 409;
      return;
    }
    if (id.empty() || credential.size() < kCredentialLetters) {
      response.status = 400;
      return;
    }
    const auto joined = is_open(secret)
                            ? std::optional(storage.Join(id, credential))
                            : storage.Redeem(secret, id, credential);
    response.status = !joined ? 401 : *joined ? 201 : 409;
  });
  server.Post("/v1/invitations", [&storage](const httplib::Request& request,
                                            httplib::Response& response) {
    if (request.body.size() < kInvitationLetters) {
      response.status = 400;
      return;
    }
    storage.Invite(request.body);
    response.status = 201;
  });
  server.Get("/v1/keys", [&storage](const auto&, httplib::Response& response) {
    response.set_content(Json(storage.Changes()).dump(), kJson);
  });
  server.Put("/v1/keys", [&storage](const httplib::Request& request,
                                    httplib::Response& response) {
    response.status = storage.PutChange(request.body) ? 201 : 409;
  });
  server.Put("/v1/vault/lock", [&storage](const httplib::Request& request,
                                          httplib::Response& response) {
    response.status = storage.RenewVault(Decode(request.body)) ? 201 : 409;
  });
  server.Get("/v1/vault", [&storage](const auto&, httplib::Response& response) {
    if (const auto vault = storage.Vault()) {
      response.set_content(Encode(*vault), kJson);
    } else {
      response.status = 404;
    }
  });
  server.Put("/v1/vault", [&storage](const httplib::Request& request,
                                     httplib::Response& response) {
    response.status = storage.CreateVault(Decode(request.body)) ? 201 : 409;
  });
  server.Get("/v1/objects",
             [&storage](const auto&, httplib::Response& response) {
               response.set_content(Encode(storage.List()), kJson);
             });
  server.Get("/v1/records",
             [&storage](const auto&, httplib::Response& response) {
               if (const auto records = storage.ListRecords()) {
                 response.set_content(Encode(*records), kJson);
               } else {
                 response.status = 404;
               }
             });
  const auto answer = [](const std::optional<Blob>& blob,
                         httplib::Response& response) {
    if (blob) {
      response.set_header(kRevisionHeader, std::to_string(blob->revision));
      response.set_content(blob->data, kBinary);
    } else {
      response.status = 404;
    }
  };
  server.Get(kObjectPath, [&storage, answer](const httplib::Request& request,
                                             httplib::Response& response) {
    answer(storage.Get(request.matches[1].str()), response);
  });
  server.Get(kRecordPath, [&storage, answer](const httplib::Request& request,
                                             httplib::Response& response) {
    answer(storage.GetRecord(request.matches[1].str()), response);
  });
  server.Put(kRecordPath, [&storage](const httplib::Request& request,
                                     httplib::Response& response) {
    if (request.body.size() > kMaxRecordBytes) {
      response.status = 413;
      return;
    }
    const auto revision = storage.PutRecord(
        request.matches[1].str(), Number(request.get_param_value("base")),
        request.body);
    if (revision) {
      response.set_header(kRevisionHeader, std::to_string(*revision));
    } else {
      response.status = 409;
    }
  });
  server.Get(
      "/v1/changes", [impl = impl_.get()](const httplib::Request& request,
                                          httplib::Response& response) {
        const std::int64_t since = Number(request.get_param_value("since"));
        std::unique_lock lock(impl->mutex);
        if (impl->waiting >= kWaitingDevices) {
          response.status = 503;
          return;
        }
        ++impl->waiting;
        impl->changed.wait_for(lock, kLongestWait, [&] {
          return impl->stopping || impl->latest > since;
        });
        --impl->waiting;
        response.set_header("Cache-Control", "no-store");
        response.set_content(std::to_string(impl->latest), "text/plain");
      });
  server.Put(kObjectPath, [&storage, impl = impl_.get()](
                              const httplib::Request& request,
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
  });
}

HttpServer::~HttpServer() {
  Stop();
}

int HttpServer::Bind(const std::string& host, int port) {
  if (port == 0) {
    port = impl_->server->bind_to_any_port(host);
  } else if (!impl_->server->bind_to_port(host, port)) {
    port = -1;
  }
  if (port < 0) throw std::runtime_error(Tr("Cannot listen on {0}", host));
  return port;
}

void HttpServer::Serve() {
  impl_->server->listen_after_bind();
}

void HttpServer::Stop() {
  {
    const std::lock_guard lock(impl_->mutex);
    impl_->stopping = true;
  }
  impl_->changed.notify_all();
  impl_->server->stop();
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
    throw std::invalid_argument(Tr("Use an http:// or https:// server URL"));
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
    throw std::invalid_argument(Tr("The server URL has no host"));
  if (scheme == "http" && !access.allow_http && !IsLoopback(host)) {
    throw std::invalid_argument(
        Tr("Plain HTTP would expose the token; use https:// or --allow-http"));
  }
  return std::make_unique<HttpRemote>(origin, std::move(prefix), access.token,
                                      access.fingerprint);
}

}  // namespace mandua::sync
