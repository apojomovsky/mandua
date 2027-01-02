// The synchronization server: stores sealed objects for one user.

#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/about.h"
#include "mandua/places.h"
#include "mandua/sync/connection.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"

namespace {

constexpr int kPort = 8787;

int Usage() {
  std::cerr << "Usage: mandua-server <data-directory> [--host <address>] "
               "[--port <number>]\n"
               "                     [--require-mount] [--http] [--from-app]\n"
               "       mandua-server <data-directory> code --address "
               "<host>[:<port>]\n"
               "       MANDUA_CODE=<code> mandua-server check\n"
               "       mandua-server <data-directory> backup\n"
               "       mandua-server <data-directory> restore <file>\n"
               "Listens on 127.0.0.1:8787 unless told otherwise. "
               "--require-mount refuses a directory\nthat would not outlive "
               "the container the server runs in.\n"
               "code prints what devices need to connect, and check tries "
               "it. --http turns "
               "encryption off, for use behind\na proxy, and takes the token "
               "from MANDUA_TOKEN. --from-app says that an app "
               "set it up, and can update it.\n";
  return 2;
}

// Stops before anything is written where it could be lost.
void RequireMount(const std::filesystem::path& directory) {
  std::ifstream file("/proc/self/mountinfo");
  const std::string mounts((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
  const auto problem = mandua::sync::MountProblem(
      mounts, std::filesystem::absolute(directory).string());
  if (!problem.empty()) throw std::runtime_error(problem);
}

int Restore(const std::filesystem::path& directory,
            const std::filesystem::path& file) {
  bool forgets = false;
  const auto replaced = mandua::sync::Restore(directory, file, &forgets);
  std::cout << "Restored " << file.string() << '\n';
  if (!replaced.empty()) {
    std::cout << "The previous data is in " << replaced.string() << '\n';
  }
  if (forgets) {
    std::cout << "The previous data could not be read. If you removed a device "
                 "after this backup, see that it is not in Devices, and remove "
                 "it again if it is.\n";
  }
  return 0;
}

int PrintCode(const std::filesystem::path& directory, std::string address) {
  const auto database = mandua::sync::ServerDatabase(directory);
  if (!std::filesystem::exists(database)) {
    throw std::runtime_error(
        "Start the server once before asking for its code");
  }
  // A colon inside brackets belongs to an IPv6 address.
  const auto colon = address.rfind(':');
  const auto bracket = address.rfind(']');
  if (colon == std::string::npos ||
      (bracket != std::string::npos && colon < bracket)) {
    address += ":" + std::to_string(kPort);
  }
  mandua::sync::ServerStore store(database);
  const auto identity = store.GetIdentity();
  const auto invitation = mandua::sync::NewInvitation();
  store.Invite(invitation);
  std::cout << mandua::sync::ConnectionCode(
                   {"https://" + address,
                    invitation,
                    false,
                    mandua::sync::Fingerprint(identity),
                    {},
                    mandua::sync::WayTo(store, identity)})
            << '\n';
  return 0;
}

// Connects as a device would, to tell whether this computer reaches a server.
int Check() {
  const char* code = std::getenv("MANDUA_CODE");
  if (code == nullptr) return Usage();
  auto access = mandua::sync::ParseConnectionCode(code);
  // What is asked is whether its port is open, and not whether a relay is.
  access.away = {};
  const auto server = mandua::sync::Connect(access);
  static_cast<void>(server->Vault());
  return 0;
}

int Run(int argc, char** argv) {
  if (argc < 2) return Usage();
  if (argc == 2 && std::string_view(argv[1]) == "check") return Check();
  const std::filesystem::path directory(argv[1]);
  const std::vector<std::string_view> arguments(argv + 2, argv + argc);
  if (arguments.size() == 1 && arguments[0] == "backup") {
    std::cout << mandua::sync::BackUp(directory).string() << '\n';
    return 0;
  }
  if (arguments.size() == 2 && arguments[0] == "restore") {
    return Restore(directory, arguments[1]);
  }
  if (arguments.size() == 3 && arguments[0] == "code" &&
      arguments[1] == "--address") {
    return PrintCode(directory, std::string(arguments[2]));
  }
  std::string host = "127.0.0.1";
  int port = kPort;
  bool http = false;
  bool from_app = false;
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const bool has_value = i + 1 < arguments.size();
    if (arguments[i] == "--require-mount") {
      RequireMount(directory);
    } else if (arguments[i] == "--http") {
      http = true;
    } else if (arguments[i] == "--from-app") {
      from_app = true;
    } else if (arguments[i] == "--host" && has_value) {
      host = arguments[++i];
    } else if (arguments[i] == "--port" && has_value) {
      port = std::stoi(std::string(arguments[++i]));
    } else {
      return Usage();
    }
  }
  const char* token = std::getenv("MANDUA_TOKEN");
  if (http && token == nullptr) return Usage();
  if (!http && token != nullptr) {
    throw std::invalid_argument(
        "MANDUA_TOKEN is for --http; otherwise the server makes its own");
  }
  const mandua::sync::DataLock lock(directory);
  mandua::sync::ServerStore store(mandua::sync::ServerDatabase(directory));
  auto server = http ? mandua::sync::HttpServer(store, std::string(token))
                     : mandua::sync::HttpServer(store, store.GetIdentity());
  // Only then can the app update it.
  if (from_app) server.TellBuild(mandua::BuildStamp());
  server.Bind(host, port);
  if (!http) server.LetItBeFound(mandua::sync::WaitingFile(directory));
  // Writes are transactions, so stopping at any point is safe.
  for (const int signal : {SIGINT, SIGTERM}) {
    std::signal(signal, [](int) {
      std::_Exit(0);
    });
  }
  std::cout << "mandua-server listening on " << host << ':' << port
            << std::endl;
  server.Serve();
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    mandua::SetPlaces(mandua::PlacesOfUser());
    return Run(argc, argv);
  } catch (const std::exception& error) {
    std::cerr << "mandua-server: " << error.what() << '\n';
    return 1;
  }
}
