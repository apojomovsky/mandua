#include "mandua/note_search.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace {

using Lines = std::vector<std::string>;

void Write(const mandua::Workspace& notes, const std::string& id,
           const std::string& text) {
  const auto path = notes.Root() / (id + ".md");
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

// Each row as it reads, with what matches between brackets.
Lines Search(mandua::Workspace& notes, const std::string& query) {
  const auto ids = notes.Listed(query, mandua::NoteOrder::kName).ids;
  Lines lines;
  for (const auto& row : mandua::SearchRows(notes, query, ids)) {
    std::string text = row.text.text;
    for (auto mark = row.text.marks.rbegin(); mark != row.text.marks.rend();
         ++mark) {
      text.insert(mark->end, "]").insert(mark->begin, "[");
    }
    if (row.line > 0) text.insert(0, "  ");
    if (!row.folder.empty()) text += " in " + row.folder;
    lines.push_back(text);
  }
  return lines;
}

}  // namespace

TEST_CASE("search: each note has its name, its folder and the lines found") {
  const TemporaryDirectory directory;
  mandua::Workspace notes(directory.Path());
  Write(notes, "trips/Salta", "# Salta\n\nThe ruta\r\n\tUn Camión rojo\r\n");
  Write(notes, "Camiones", "nothing\n");
  Write(notes, "Other", "broad\n");
  CHECK(Search(notes, "camion") ==
        Lines{"[Camion]es", "Salta in trips", "  Un [Camión] rojo"});
  // A word in the folder and another in the text.
  CHECK(Search(notes, "TRIPS ruta") == Lines{"Salta in trips", "  The [ruta]"});
  // Punctuation around a word does not matter, as for the index.
  CHECK(Search(notes, "\"ruta\" -") == Lines{"Salta in trips", "  The [ruta]"});
  CHECK(Search(notes, "road").empty());
  CHECK(Search(notes, "!!").empty());
}

TEST_CASE("search: only the lines with the most words, and a few of them") {
  const TemporaryDirectory directory;
  mandua::Workspace notes(directory.Path());
  const std::string body =
      "the\nred car\nthe red\nred, the\nthe old red\nred the 4\nthe red 5\n";
  Write(notes, "a", body);
  CHECK(Search(notes, "the red") == Lines{"a", "  [the] [red]",
                                          "  [red], [the]", "  [the] old [red]",
                                          "  2 more lines"});
  const auto rows = mandua::SearchRows(notes, "the red", {"a"});
  REQUIRE(rows.size() == 5);
  // The name leads to the first line, and the last row to the first left out.
  CHECK(rows[0].at == body.find("the red\n"));
  CHECK(rows[1].at == rows[0].at);
  CHECK(rows[4].at == body.find("red the 4"));
  CHECK(rows[4].line == 4);
}

TEST_CASE("search: what was found is at the beginning of a narrow row") {
  const TemporaryDirectory directory;
  mandua::Workspace notes(directory.Path());
  Write(notes, "a", "Some words that come long before the needle, and more\n");
  CHECK(Search(notes, "needle") == Lines{"a", "  …the [needle], and more"});
}

TEST_CASE("search: of a great many notes, the last open at their line too") {
  const TemporaryDirectory directory;
  mandua::Workspace notes(directory.Path());
  for (int i = 0; i < 101; ++i) Write(notes, std::to_string(i), "one\ntwo\n");
  const auto ids = notes.Listed("two", mandua::NoteOrder::kName).ids;
  const auto rows = mandua::SearchRows(notes, "two", ids);
  CHECK(rows.size() == 201);
  CHECK_FALSE(rows.back().at);
  CHECK(mandua::PlaceFound(notes, "two", rows.back().id) == 4);
  CHECK_FALSE(mandua::PlaceFound(notes, "100", rows.back().id));
}

TEST_CASE("search: a key is quick with five thousand notes", "[time]") {
  const TemporaryDirectory directory;
  mandua::Workspace notes(directory.Path());
  std::string body;
  for (int i = 0; i < 60; ++i) {
    body += "a line with ten words or so, as árbol " + std::to_string(i) + "\n";
  }
  for (int i = 0; i < 5000; ++i) {
    const auto folder = "Part " + std::to_string(i / 50);
    Write(notes, folder + "/Note " + std::to_string(i), body);
    // Files this new are read again each time.
    std::filesystem::last_write_time(
        directory.Path() / folder / ("Note " + std::to_string(i) + ".md"),
        std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));
  }
  static_cast<void>(notes.Notes("first"));
  // In every note, and in a few.
  for (const std::string query : {"a", "arbol line", "4321"}) {
    std::chrono::duration<double, std::milli> best{1e9};
    for (int i = 0; i < 5; ++i) {
      const auto start = std::chrono::steady_clock::now();
      CHECK_FALSE(Search(notes, query).empty());
      best = std::min<std::chrono::duration<double, std::milli>>(
          best, std::chrono::steady_clock::now() - start);
    }
    CAPTURE(query, best.count());
    CHECK(best.count() < 50);
  }
}
