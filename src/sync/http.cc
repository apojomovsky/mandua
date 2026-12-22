// The HTTP protocol, both sides:
//   GET/PUT /v1/vault             JSON, binary fields in hex
//   GET     /v1/objects           JSON [[id, revision], ...]
//   GET     /v1/objects/<id>      sealed bytes, revision in a header
//   PUT     /v1/objects/<id>?base=<revision>
#include "mandua/sync/http.h"

#include <httplib.h>
#include <sodium.h>

#include <atomic>
#include <charconv>
#include <filesystem>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;

constexpr const char* kRevisionHeader = "X-Mandua-Revision";
constexpr const char* kObjectPath = "/v1/objects/([0-9a-f]{64})";
constexpr const char* kBinary = "application/octet-stream";
constexpr const char* kJson = "application/json";

std::string Unhex(const std::string& hex) {
  std::string bytes(hex.size() / 2, '\0');
  std::size_t length = 0;
  if (sodium_hex2bin(Bytes(bytes), bytes.size(), hex.data(), hex.size(),
                     nullptr, &length, nullptr) != 0 ||
      length * 2 != hex.size()) {
    throw std::runtime_error("Invalid hexadecimal field");
  }
  return bytes;
}

std::string Encode(const VaultRecord& vault) {
  return Json{{"id", vault.id},
              {"salt", Hex(vault.salt)},
              {"operations", vault.operations},
              {"memory", vault.memory},
              {"passphrase", Hex(vault.passphrase_wrap)},
              {"recovery", Hex(vault.recovery_wrap)}}
      .dump();
}

VaultRecord Decode(const std::string& text) {
  const Json json = Json::parse(text);
  return {json.at("id").get<std::string>(),
          Unhex(json.at("salt").get<std::string>()),
          json.at("operations").get<std::uint64_t>(),
          json.at("memory").get<std::uint64_t>(),
          Unhex(json.at("passphrase").get<std::string>()),
          Unhex(json.at("recovery").get<std::string>())};
}

std::int64_t Number(const std::string& text) {
  std::int64_t value = 0;
  const auto* end = text.data() + text.size();
  const auto [stop, error] = std::from_chars(text.data(), end, value);
  if (error != std::errc() || stop != end || value < 0) {
    throw std::runtime_error("Invalid revision");
  }
  return value;
}

class HttpRemote : public Remote {
 public:
  HttpRemote(const std::string& origin, std::string prefix,
             const std::string& token)
      : client_(origin), prefix_(std::move(prefix)) {
    if (!client_.is_valid()) throw std::invalid_argument("Invalid server URL");
    client_.set_bearer_token_auth(token);
    client_.set_keep_alive(true);
    // Otherwise small requests wait out the peer's delayed acknowledgement.
    client_.set_tcp_nodelay(true);
    client_.set_connection_timeout(10);
    client_.set_read_timeout(120);
    client_.set_write_timeout(120);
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

  std::vector<RemoteObject> List() override {
    const auto response = Check(Ready().Get(prefix_ + "/v1/objects"), {200});
    std::vector<RemoteObject> objects;
    for (const auto& entry : Json::parse(response.body)) {
      objects.push_back(
          {entry.at(0).get<std::string>(), entry.at(1).get<std::int64_t>()});
    }
    return objects;
  }

  std::optional<Blob> Get(std::string_view id) override {
    const auto response = Check(Ready().Get(Object(id)), {200, 404});
    if (response.status == 404) return std::nullopt;
    return Blob{Number(response.get_header_value(kRevisionHeader)),
                response.body};
  }

  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override {
    const auto response =
        Check(Ready().Put(Object(id) + "?base=" + std::to_string(base),
                          data.data(), data.size(), kBinary),
              {200, 409});
    if (response.status == 409) return std::nullopt;
    return Number(response.get_header_value(kRevisionHeader));
  }

 private:
  httplib::Client& Ready() {
    if (cancelled_) throw std::runtime_error("Synchronization was cancelled");
    return client_;
  }

  std::string Object(std::string_view id) const {
    return prefix_ + "/v1/objects/" + std::string(id);
  }

  static httplib::Response Check(const httplib::Result& result,
                                 std::initializer_list<int> expected) {
    if (!result) {
      throw std::runtime_error("Cannot reach the server: " +
                               httplib::to_string(result.error()));
    }
    for (const int status : expected) {
      if (result->status == status) return *result;
    }
    if (result->status == 401) {
      throw std::runtime_error("The server rejected the token");
    }
    throw std::runtime_error("The server answered " +
                             std::to_string(result->status));
  }

  httplib::Client client_;
  std::string prefix_;
  std::atomic<bool> cancelled_{false};
};

bool IsLoopback(std::string_view host) {
  return host == "localhost" || host == "[::1]" ||
         (host.starts_with("127.") &&
          host.find_first_not_of("0123456789.") == std::string_view::npos);
}

}  // namespace

struct HttpServer::Impl {
  httplib::Server server;
};

HttpServer::HttpServer(Remote& storage, std::string token)
    : impl_(std::make_unique<Impl>()) {
  if (token.size() < 16) {
    throw std::invalid_argument("The token needs at least 16 characters");
  }
  auto& server = impl_->server;
  server.set_payload_max_length(kMaxObjectBytes);
  server.set_tcp_nodelay(true);
  server.set_keep_alive_max_count(100000);
  // Runs before the body of a request is read.
  const std::string expected = Hash("Bearer " + token, {});
  server.set_pre_routing_handler([expected](const httplib::Request& request,
                                            httplib::Response& response) {
    const std::string given =
        Hash(request.get_header_value("Authorization"), {});
    if (sodium_memcmp(given.data(), expected.data(), expected.size()) == 0) {
      return httplib::Server::HandlerResponse::Unhandled;
    }
    response.status = 401;
    return httplib::Server::HandlerResponse::Handled;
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
               Json objects = Json::array();
               for (const auto& object : storage.List()) {
                 objects.push_back({object.id, object.revision});
               }
               response.set_content(objects.dump(), kJson);
             });
  server.Get(kObjectPath, [&storage](const httplib::Request& request,
                                     httplib::Response& response) {
    if (const auto blob = storage.Get(request.matches[1].str())) {
      response.set_header(kRevisionHeader, std::to_string(blob->revision));
      response.set_content(blob->data, kBinary);
    } else {
      response.status = 404;
    }
  });
  server.Put(kObjectPath, [&storage](const httplib::Request& request,
                                     httplib::Response& response) {
    const auto revision =
        storage.Put(request.matches[1].str(),
                    Number(request.get_param_value("base")), request.body);
    if (revision) {
      response.set_header(kRevisionHeader, std::to_string(*revision));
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
    port = impl_->server.bind_to_any_port(host);
  } else if (!impl_->server.bind_to_port(host, port)) {
    port = -1;
  }
  if (port < 0) throw std::runtime_error("Cannot listen on " + host);
  return port;
}

void HttpServer::Serve() {
  impl_->server.listen_after_bind();
}

void HttpServer::Stop() {
  impl_->server.stop();
}

void HttpServer::WaitUntilReady() {
  impl_->server.wait_until_ready();
}

std::unique_ptr<Remote> ConnectHttp(const std::string& url,
                                    const std::string& token, bool allow_http) {
  const auto scheme_end = url.find("://");
  const std::string scheme = url.substr(0, scheme_end);
  if (scheme_end == std::string::npos ||
      (scheme != "http" && scheme != "https") ||
      url.find_first_of("@?# ") != std::string::npos) {
    throw std::invalid_argument("Use an http:// or https:// server URL");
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
  if (host.empty()) throw std::invalid_argument("The server URL has no host");
  if (scheme == "http" && !allow_http && !IsLoopback(host)) {
    throw std::invalid_argument(
        "Plain HTTP would expose the token; use https:// or --allow-http");
  }
  return std::make_unique<HttpRemote>(origin, std::move(prefix), token);
}

}  // namespace mandua::sync
