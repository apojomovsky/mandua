#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

#include "mcp/server.h"

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: mandua-mcp <notes-directory>\n";
    return 2;
  }
  try {
    mandua::Workspace workspace{std::filesystem::path(argv[1])};
    mandua::mcp::Server server(workspace);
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
