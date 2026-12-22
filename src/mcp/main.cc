#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"

#include "mcp/server.h"

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: mandua-mcp <notes-directory>\n";
    return 2;
  }
  try {
    const std::filesystem::path root(argv[1]);
    mandua::Workspace workspace{root};
    mandua::sync::AutoSync sync(mandua::sync::DeviceJob(root), {},
                                mandua::LoadSettings(root).auto_sync);
    workspace.OnChange([&sync] {
      sync.Changed();
    });
    mandua::mcp::Server server(workspace, [&sync] {
      return sync.Run();
    });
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
