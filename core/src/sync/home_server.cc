#include "mandua/sync/home_server.h"

#include <array>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

#include "mandua/language.h"
#include "mandua/places.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/http.h"
#include "mandua/sync/identity.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"

#include "sync/finder.h"
#include "sync/home_data.h"
#include "sync/http_library.h"
#include "sync/secret_files.h"

namespace mandua::sync {
namespace {

constexpr std::string_view kHere = "https://127.0.0.1:";

void Close(socket_t socket) {
#ifdef _WIN32
  closesocket(socket);
#else
  close(socket);
#endif
}

}  // namespace

std::string AddressHere() {
  // Asks the system which address it would use. This kind of socket sends
  // nothing on connecting.
  const auto socket = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (socket == INVALID_SOCKET) return {};
  sockaddr_in away = {};
  away.sin_family = AF_INET;
  away.sin_port = htons(9);
  inet_pton(AF_INET, "192.0.2.1", &away.sin_addr);
  sockaddr_in here = {};
  socklen_t size = sizeof(here);
  std::array<char, INET_ADDRSTRLEN> text = {};
  const bool found =
      connect(socket, reinterpret_cast<const sockaddr*>(&away), sizeof(away)) ==
          0 &&
      getsockname(socket, reinterpret_cast<sockaddr*>(&here), &size) == 0 &&
      inet_ntop(AF_INET, &here.sin_addr, text.data(), text.size()) != nullptr;
  Close(socket);
  return found ? text.data() : std::string();
}

bool IsThisDevice(const std::string& address) {
  sockaddr_in place = {};
  place.sin_family = AF_INET;
  if (inet_pton(AF_INET, address.c_str(), &place.sin_addr) != 1) return false;
  const auto socket = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (socket == INVALID_SOCKET) return false;
  // Only its own can be taken.
  const bool own = bind(socket, reinterpret_cast<const sockaddr*>(&place),
                        sizeof(place)) == 0;
  Close(socket);
  return own;
}

ServerAccess AsOthersReach(const std::filesystem::path& root,
                           ServerAccess access) {
  // An always-on device may be in this computer too, for other folders of it.
  const auto served = FindServed(root);
  if (!served || access.url != UrlHere(served->port)) {
    return access;
  }
  const auto address = AddressHere();
  if (address.empty() || address.starts_with("127.")) {
    throw std::runtime_error(Tr("This computer is not in a local network"));
  }
  access.url = "https://" + address + ":" + access.url.substr(kHere.size());
  return access;
}

bool SharesItself(const std::filesystem::path& root) {
  try {
    const auto config = LoadConfig(root);
    const auto served = FindServed(root);
    return config && served && config->server.url == UrlHere(served->port);
  } catch (const std::exception&) {
    return false;
  }
}

struct HomeServer::Impl {
  explicit Impl(const std::filesystem::path& directory)
      : lock(directory),
        store(ServerDatabase(directory)),
        identity(store.GetIdentity()),
        http(store, identity) {}

  DataLock lock;
  ServerStore store;
  Identity identity;
  HttpServer http;
  int port = 0;
  std::thread thread;
  // So that the others find it when its address changes.
  std::unique_ptr<Beacon> beacon;
};

HomeServer::HomeServer(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {
  impl_->thread = std::thread([&http = impl_->http] {
    http.Serve();
  });
  impl_->http.WaitUntilReady();
  impl_->beacon =
      std::make_unique<Beacon>(Fingerprint(impl_->identity), impl_->port);
}

HomeServer::~HomeServer() {
  impl_->http.Stop();
  impl_->thread.join();
}

std::unique_ptr<HomeServer> HomeServer::Start(const std::filesystem::path& root,
                                              const std::string& name,
                                              int port) {
  auto impl = std::make_unique<Impl>(ServedData(name));
  // Others keep the port, so it has to be the same every time.
  impl->port = impl->http.Bind("0.0.0.0", port);
  if (port == 0) KeepServed(root, {name, impl->port});
  return std::unique_ptr<HomeServer>(new HomeServer(std::move(impl)));
}

std::unique_ptr<HomeServer> HomeServer::Create(
    const std::filesystem::path& root, bool anew) {
  if (!KeepsSecrets()) {
    throw std::runtime_error(
        Tr("There is no lasting place here for the key to the notes. Start "
           "Mandu'a with its own commands"));
  }
  // What was held went to an always-on device, which has the same key.
  const auto served = FindServed(root);
  if (served && !anew && !Held::Is(ServerDatabase(ServedData(served->name)))) {
    return Start(root, served->name, served->port);
  }
  return Start(root, NewSecretName(), 0);
}

std::unique_ptr<HomeServer> HomeServer::Resume(
    const std::filesystem::path& root) {
  const auto config = LoadConfig(root);
  const auto served = FindServed(root);
  // It may use an always-on device since.
  if (!config || !served || config->server.url != UrlHere(served->port)) {
    return nullptr;
  }
  try {
    auto server = Start(root, served->name, served->port);
    // It was to go elsewhere, and the program ended before.
    Held::End(ServerDatabase(ServedData(served->name)));
    return server;
  } catch (const Busy&) {
    return nullptr;
  }
}

bool HomeServer::Serves(const ServerAccess& access) const {
  return access.url == UrlHere(impl_->port);
}

ServerAccess HomeServer::Invite() {
  const auto invitation = NewInvitation();
  impl_->store.Invite(invitation);
  return {UrlHere(impl_->port), invitation, false,
          Fingerprint(impl_->identity)};
}

}  // namespace mandua::sync
