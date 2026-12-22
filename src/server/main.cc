// The synchronization server: stores sealed objects for one user.

#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"

namespace {

int Usage() {
  std::cerr << "Usage: MANDUA_TOKEN=<secret> mandua-server <data-directory> "
               "[--host <address>] [--port <number>]\n"
               "Listens on 127.0.0.1:8787 unless told otherwise.\n";
  return 2;
}

int Run(int argc, char** argv) {
  if (argc < 2 || argc % 2 != 0) return Usage();
  std::string host = "127.0.0.1";
  int port = 8787;
  for (int i = 2; i + 1 < argc; i += 2) {
    const std::string_view option(argv[i]);
    if (option == "--host") {
      host = argv[i + 1];
    } else if (option == "--port") {
      port = std::stoi(argv[i + 1]);
    } else {
      return Usage();
    }
  }
  const char* token = std::getenv("MANDUA_TOKEN");
  if (token == nullptr) return Usage();
  mandua::sync::ServerStore store(std::filesystem::path(argv[1]) /
                                  "server.sqlite");
  mandua::sync::HttpServer server(store, token);
  server.Bind(host, port);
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
    return Run(argc, argv);
  } catch (const std::exception& error) {
    std::cerr << "mandua-server: " << error.what() << '\n';
    return 1;
  }
}
