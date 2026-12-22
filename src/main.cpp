#include <exception>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

#include "mandua/markdown_store.h"
#include "mandua/search_index.h"
#include "mandua/workspace.h"

namespace {

int usage() {
  std::cerr << "Usage: mandua <notes-directory> list\n"
               "       mandua <notes-directory> show|put|delete <id>\n"
               "       mandua <notes-directory> search <phrase>\n"
               "put reads Markdown from standard input.\n";
  return 2;
}

int run(int argc, char** argv) {
  if (argc < 3) return usage();
  const std::string_view command(argv[2]);
  if ((command == "list" && argc != 3) ||
      ((command == "show" || command == "put" || command == "delete" ||
        command == "search") &&
       argc != 4) ||
      (command != "list" && command != "show" && command != "put" &&
       command != "delete" && command != "search")) {
    return usage();
  }
  const mandua::MarkdownStore store(argv[1]);
  if (command == "list") {
    for (const auto& id : store.list()) std::cout << id << '\n';
  } else if (command == "show") {
    const auto note = store.read(argv[3]);
    if (!note) {
      std::cerr << "Note not found: " << argv[3] << '\n';
      return 1;
    }
    std::cout << *note;
  } else if (command == "search") {
    mandua::SearchIndex index(std::filesystem::path(argv[1]) / ".mandua" /
                              "index.sqlite");
    index.refresh(store);
    for (const auto& id : index.search(argv[3])) std::cout << id << '\n';
  } else if (command == "put") {
    const std::string text((std::istreambuf_iterator<char>(std::cin)),
                           std::istreambuf_iterator<char>());
    if (std::cin.bad()) throw std::runtime_error("Cannot read standard input");
    store.save(argv[3], text);
  } else if (!mandua::Workspace(argv[1]).trash(argv[3])) {
    std::cerr << "Note not found: " << argv[3] << '\n';
    return 1;
  }
  if (!std::cout) throw std::runtime_error("Cannot write standard output");
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& error) {
    std::cerr << "mandua: " << error.what() << '\n';
    return 1;
  }
}
