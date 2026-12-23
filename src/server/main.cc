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

#include "mandua/sync/data_directory.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"

namespace {

int Usage() {
  std::cerr << "Usage: MANDUA_TOKEN=<secret> mandua-server <data-directory> "
               "[--host <address>] [--port <number>] [--require-mount]\n"
               "       mandua-server <data-directory> backup\n"
               "       mandua-server <data-directory> restore <file>\n"
               "Listens on 127.0.0.1:8787 unless told otherwise. "
               "--require-mount refuses a directory\nthat would not outlive "
               "the container the server runs in.\n";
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
  const auto replaced = mandua::sync::Restore(directory, file);
  std::cout << "Restored " << file.string() << '\n';
  if (!replaced.empty()) {
    std::cout << "The previous data is in " << replaced.string() << '\n';
  }
  return 0;
}

int Run(int argc, char** argv) {
  if (argc < 2) return Usage();
  const std::filesystem::path directory(argv[1]);
  const std::vector<std::string_view> arguments(argv + 2, argv + argc);
  if (arguments.size() == 1 && arguments[0] == "backup") {
    std::cout << mandua::sync::BackUp(directory).string() << '\n';
    return 0;
  }
  if (arguments.size() == 2 && arguments[0] == "restore") {
    return Restore(directory, arguments[1]);
  }
  std::string host = "127.0.0.1";
  int port = 8787;
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const bool has_value = i + 1 < arguments.size();
    if (arguments[i] == "--require-mount") {
      RequireMount(directory);
    } else if (arguments[i] == "--host" && has_value) {
      host = arguments[++i];
    } else if (arguments[i] == "--port" && has_value) {
      port = std::stoi(std::string(arguments[++i]));
    } else {
      return Usage();
    }
  }
  const char* token = std::getenv("MANDUA_TOKEN");
  if (token == nullptr) return Usage();
  const mandua::sync::DataLock lock(directory);
  mandua::sync::ServerStore store(mandua::sync::ServerDatabase(directory));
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
