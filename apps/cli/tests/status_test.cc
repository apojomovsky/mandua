#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/sync/sync.h"
#include "mandua/sync/vault.h"

#include "cli/status_command.h"
#include "english_in.h"
#include "test_directory.h"
#include "test_server.h"

namespace {

namespace fs = std::filesystem;

// The home directory of this test.
class Home {
 public:
  fs::path operator/(const char* name) const {
    return mandua::CurrentPlaces().home / name;
  }
};

std::string Entry(const fs::path& command, const std::string& arguments) {
  return R"({"mcpServers":{"mandua":{"command":")" + command.string() +
         R"(","args":[)" + arguments + "]}}}";
}

const mandua::Finding& About(const std::vector<mandua::Finding>& all,
                             const std::string& subject) {
  for (const auto& finding : all) {
    if (finding.subject == subject) return finding;
  }
  FAIL("Nothing about " << subject);
  return all.front();
}

}  // namespace

TEST_CASE("one folder of notes is remembered") {
  const Home home;
  CHECK(mandua::NotesFolder() == home / "mandua-notes");
  mandua::RememberNotesFolder(home / "my notes/");
  CHECK(mandua::NotesFolder() == home / "my notes");
  std::ofstream(mandua::ConfigPath(), std::ios::app) << "later=kept\n";
  mandua::RememberNotesFolder(home / "other/../more");
  CHECK(mandua::NotesFolder() == home / "more");
  CHECK(mandua::ReadLines(mandua::ConfigPath()).size() == 2);
}

TEST_CASE("status tells what an agent uses") {
  const Home home;
  const auto notes = home / "mandua-notes";
  const auto program = home / "mandua";
  fs::create_directories(notes);
  fs::create_directories(home / "other");
  std::ofstream(program) << "x";

  CHECK_FALSE(mandua::LookAtAgent("", notes));
  CHECK_FALSE(mandua::LookAtAgent("[1]", notes));
  CHECK_FALSE(mandua::LookAtAgent(R"({"mcpServers":{"a":{}}})", notes));

  auto found = mandua::LookAtAgent(Entry(program, R"("mcp")"), notes);
  REQUIRE(found);
  CHECK(found->text == "uses ~/mandua-notes, and can change notes");
  CHECK(found->fix.empty());
  found = mandua::LookAtAgent(Entry(program, R"("mcp","--read-only")"), notes);
  CHECK(found->text == "uses ~/mandua-notes, and can only read");

  const auto other = '"' + (home / "other").string() + '"';
  found = mandua::LookAtAgent(Entry(program, other), notes);
  CHECK(found->text.find("another folder") != std::string::npos);
  CHECK(found->fix == "mandua agent install");
  std::ofstream(home / "launcher")
      << "notes='" << (home / "other").string() << "'\n";
  found = mandua::LookAtAgent(Entry(home / "launcher", ""), notes);
  CHECK(found->text.find("~/other") != std::string::npos);

  found = mandua::LookAtAgent(Entry("/nowhere/mandua-mcp", ""), notes);
  CHECK(found->text.find("not on this computer") != std::string::npos);
  CHECK(found->fix == "mandua agent install");
}

TEST_CASE("status tells how the folder and the server are") {
  const Home home;
  const auto notes = home / "mandua-notes";
  auto all = mandua::LookAtEverything(notes);
  CHECK_FALSE(About(all, "Notes").fix.empty());

  fs::create_directories(notes);
  std::ofstream(notes / "a.md") << "a";
  all = mandua::LookAtEverything(notes);
  CHECK(About(all, "Notes").text == "~/mandua-notes, 1 note");
  CHECK(About(all, "Server").text.find("this computer only") !=
        std::string::npos);
  CHECK(About(all, "Server").fix == "mandua connect");

  TestServer server;
  const auto remote = mandua::sync::Connect(server.Access());
  const auto key =
      mandua::sync::CreateVault(*remote, "correct horse", {1, 8192}).key;
  mandua::sync::SaveConfig(notes, {server.Access(), key});
  CHECK(About(mandua::LookAtEverything(notes), "Server").fix == "mandua sync");
  mandua::sync::Synchronize(notes, *remote, key);
  all = mandua::LookAtEverything(notes);
  CHECK(About(all, "Server").text.find("answers. Synced just now") !=
        std::string::npos);
  CHECK(About(all, "Server").fix.empty());

  server.Stop();
  all = mandua::LookAtEverything(notes);
  CHECK(About(all, "Server").text.find("does not answer") != std::string::npos);
  CHECK_FALSE(About(all, "Server").fix.empty());
}

TEST_CASE("status is told in Spanish") {
  const Home home;
  const auto notes = home / "mandua-notes";
  fs::create_directories(notes);
  const Speaking spanish("es");
  const auto all = mandua::LookAtEverything(notes);
  CHECK(About(all, "Notas").text == "~/mandua-notes, 0 notas");
  CHECK(About(all, "Servidor").text ==
        "ninguno: estas notas están solo en esta computadora");
  for (const auto& finding : all) {
    INFO(finding.text);
    CHECK(EnglishIn(finding.subject + '\n' + finding.text).empty());
  }
}
