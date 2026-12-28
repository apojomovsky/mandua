#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

#include "mandua/files.h"
#include "mandua/places.h"
#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"

#include "mcp/export.h"
#include "mcp/freshness.h"
#include "mcp/server.h"

namespace {

// Clients give up on a call after a minute or so.
constexpr auto kPatience = std::chrono::seconds(10);

bool Connected(const std::filesystem::path& root) {
  return mandua::sync::DeviceJob(root).ready();
}

std::string Place(const std::filesystem::path& root) {
  const auto folder = mandua::ShortPath(mandua::HostPath(root, {}));
  if (Connected(root)) {
    return "The notes are in " + folder +
           ", synchronized with the user's server.";
  }
  return "The notes are in " + folder +
         " on this computer only: no other device will get them unless the "
         "user connects that folder, with Connect an Always-On Device in the "
         "app.";
}

}  // namespace

int main(int argc, char** argv) {
  mandua::SetPlaces(mandua::PlacesOfUser());
  const bool read_only =
      argc == 3 && std::string_view(argv[2]) == "--read-only";
  if (argc != 2 && !read_only) {
    std::cerr << "Usage: mandua-mcp <notes-directory> [--read-only]\n";
    return 2;
  }
  try {
    const std::filesystem::path root(argv[1]);
    mandua::Workspace workspace{root};
    const bool automatic = mandua::LoadSettings(root).auto_sync;
    mandua::mcp::Freshness freshness(automatic, kPatience);
    mandua::sync::AutoSync sync(
        mandua::sync::DeviceJob(root),
        [&freshness](const mandua::sync::AutoStatus& status) {
          freshness.Told(status);
        },
        automatic);
    workspace.OnChange([&sync] {
      sync.Changed();
    });
    mandua::mcp::Server server(
        workspace,
        [&sync] {
          return sync.Run();
        },
        {.read_only = read_only,
         .warning =
             [&] {
               return freshness.Warning();
             },
         .place =
             [&] {
               return Place(root);
             },
         .after_change =
             [&] {
               return Connected(root) ? std::string() : "Saved. " + Place(root);
             },
         .pdf =
             [&](const std::string& id, const std::string& profile) {
               const auto program =
                   std::filesystem::read_symlink("/proc/self/exe");
               return mandua::mcp::Export(program.parent_path() / "mandua-pdf",
                                          root, id, profile);
             }});
    for (std::string line; std::getline(std::cin, line);) {
      if (line.empty()) continue;
      if (const auto response = server.Handle(line)) {
        std::cout << *response << '\n' << std::flush;
      }
    }
  } catch (const std::exception& error) {
    std::cerr << "mandua-mcp: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
