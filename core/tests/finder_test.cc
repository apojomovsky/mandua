#include "mandua/finder.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/fuzzy.h"
#include "mandua/recent_notes.h"

#include "test_directory.h"

namespace {

using mandua::Finder;
using mandua::FuzzyFilter;
using mandua::FuzzyQuery;
using mandua::RecentNotes;
using mandua::Span;
using Names = std::vector<std::string>;

// The parts of a text that are highlighted, separated by bars.
std::string Marked(const mandua::MarkedText& text) {
  std::string marked;
  for (const auto& mark : text.marks) {
    if (!marked.empty()) marked += "|";
    marked += text.text.substr(mark.begin, mark.end - mark.begin);
  }
  return marked;
}

std::string Marked(std::string_view query, const std::string& text) {
  const auto match = FuzzyQuery(query).Match(text);
  return match ? Marked(mandua::MarkedText{text, match->marks}) : "none";
}

void Write(const mandua::Workspace& notes, const std::string& id,
           const std::string& text) {
  const auto path = notes.Root() / (id + ".md");
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

Names Ids(const std::vector<mandua::FoundNote>& found) {
  Names ids;
  for (const auto& note : found) {
    ids.push_back((note.by_text ? "text:" : "") + note.id);
  }
  return ids;
}

}  // namespace

TEST_CASE("fuzzy matching prefers filenames and word starts") {
  const std::vector<std::string> ids{"meetings/random", "projects/Road map",
                                     "broadcast mop"};
  REQUIRE(mandua::FuzzyFilter(ids, "").size() == 3);
  REQUIRE(mandua::FuzzyFilter(ids, "rm").front() == "projects/Road map");
  REQUIRE(mandua::FuzzyFilter(ids, "ROAD MAP").front() == "projects/Road map");
  REQUIRE(mandua::FuzzyFilter(ids, "zzz").empty());
}

TEST_CASE("An exact word outranks letters scattered over other entries") {
  const std::vector<std::string> titles = {"Split Right", "Toggle Light Theme"};
  REQUIRE(mandua::FuzzyFilter(titles, "light").front() == "Toggle Light Theme");
}

TEST_CASE("fuzzy: words match in any order, without case or accents") {
  CHECK(Marked("map road", "projects/Road map") == "Road|map");
  CHECK(Marked("proj map", "projects/Road map") == "proj|map");
  CHECK(Marked("cancion", "Canción") == "Canción");
  CHECK(Marked("CANCIÓN", "cancion") == "cancion");
  CHECK(Marked("nandu", "ñandú") == "ñandú");
  // Also when the accent is a character of its own.
  CHECK(Marked("tesai", "Tesa\u0303i") == "Tesa\u0303i");
  CHECK(Marked("y", "\u1ef9") == "\u1ef9");
  CHECK(Marked("mandu’a", "Mandu'a") == "Mandu'a");
  CHECK(Marked("road zebra", "Road map") == "none");
  // Not text at all.
  CHECK(Marked("a", "\xff\xc3") == "none");
  CHECK(Marked("b", "\xff b") == "b");
}

TEST_CASE("fuzzy: starts of words and slips match, scattered letters do not") {
  CHECK(Marked("rm", "Road map") == "R|m");
  CHECK(Marked("romap", "Road map") == "Ro|map");
  CHECK(Marked("grocries", "Groceries") == "Groc|ries");
  CHECK(Marked("tea", "the long tale of an area") == "none");
  // The best place, not the first.
  CHECK(Marked("map", "my amazing map") == "map");
  CHECK(FuzzyFilter({"broad", "Abroad road", "Road", "Road trip"}, "road") ==
        Names{"Road", "Road trip", "Abroad road", "broad"});
  CHECK(FuzzyFilter({"road/x", "x/road"}, "road") == Names{"x/road", "road/x"});
}

TEST_CASE("finder: the line found has no line end of Windows") {
  TemporaryDirectory temporary;
  mandua::Workspace notes(temporary.Path());
  Write(notes, "Trip", "# Trip\r\n\r\nThe long road\r\nhome\r\n");
  Finder finder(notes, "");
  const auto found = finder.Find("long road");
  REQUIRE(found.size() == 1);
  CHECK(found[0].line.text == "The long road");
}

TEST_CASE("finder: names come first, then text with the line found") {
  TemporaryDirectory temporary;
  mandua::Workspace notes(temporary.Path());
  Write(notes, "projects/Road map", "# Road map\n\nroad map\n");
  Write(notes, "Trip", "# Trip\n\nOne road.\n  - the Map of the róad\n");
  Write(notes, "Other", "# Other\n\nbroad mapping\n");
  Finder finder(notes, "");
  const auto found = finder.Find("road map");
  REQUIRE(Ids(found) == Names{"projects/Road map", "text:Trip"});
  CHECK(Marked(found[0].name) == "Road|map");
  CHECK(found[0].folder.text == "projects");
  CHECK(found[1].line.text == "- the Map of the róad");
  CHECK(Marked(found[1].line) == "Map|róad");
  CHECK(notes.Read("Trip")->substr(found[1].at, 3) == "Map");
  // Words may be only started, but not less than two letters.
  CHECK(Ids(finder.Find("mapp")) == Names{"text:Other"});
  CHECK(Ids(finder.Find("w")).empty());
  CHECK(finder.Find("!!").empty());
  CHECK(finder.Find("\"").empty());
  CHECK(finder.Exists("Trip"));
  CHECK_FALSE(finder.Exists("trip"));
}

TEST_CASE("finder: a match far into a long line is still seen") {
  TemporaryDirectory temporary;
  mandua::Workspace notes(temporary.Path());
  std::string line;
  for (int i = 0; i < 100; ++i) line += "ñu ";
  Write(notes, "a", line + "needle" + line);
  const auto found = Finder(notes, "").Find("needle");
  REQUIRE(found.size() == 1);
  CHECK(found[0].line.text.starts_with("…"));
  CHECK(found[0].line.text.find("needle") < 80);
  CHECK(found[0].line.text.size() < 400);
  CHECK(mandua::IsValidUtf8(found[0].line.text));
  CHECK(Marked(found[0].line) == "needle");
}

TEST_CASE("finder: it says when the text of more notes has the words") {
  TemporaryDirectory temporary;
  mandua::Workspace notes(temporary.Path());
  for (int i = 0; i < 20; ++i) Write(notes, std::to_string(i), "a road\n");
  Finder all(notes, "");
  CHECK(all.Find("road").size() == 20);
  CHECK_FALSE(all.MoreTexts());
  Write(notes, "another", "a road\n");
  Finder some(notes, "");
  CHECK(some.Find("road").size() == 20);
  CHECK(some.MoreTexts());
  CHECK(some.Find("another").size() == 1);
  CHECK_FALSE(some.MoreTexts());
}

TEST_CASE("finder: without a query, notes used lately come first") {
  TemporaryDirectory temporary;
  mandua::Workspace notes(temporary.Path());
  for (const char* id : {"a", "b", "c", "d"}) Write(notes, id, "x");
  for (const char* id : {"gone", "a", "c", "b"}) {
    mandua::RememberNote(notes.Root(), id);
  }
  CHECK(Ids(Finder(notes, "b").Find("")) == Names{"c", "a", "b", "d"});
  CHECK(Ids(Finder(notes, "").Find("  ")) == Names{"b", "c", "a", "d"});
  notes.Rename("c", "folder/e");
  CHECK(Ids(Finder(notes, "b").Find("")).front() == "folder/e");
  notes.RenameFolder("folder", "box");
  CHECK(Ids(Finder(notes, "b").Find("")).front() == "box/e");
  // Between similar matches, the one used lately wins.
  Write(notes, "Plan one", "x");
  Write(notes, "Plan two!", "x");
  mandua::RememberNote(notes.Root(), "Plan two!");
  CHECK(Ids(Finder(notes, "").Find("plan")).front() == "Plan two!");
}

TEST_CASE("recent: a note counts once it was shown for a while") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  using std::chrono::milliseconds;
  const auto start = mandua::NoteVisits::Clock::now();
  {
    mandua::NoteVisits visits(root);
    visits.Show("read", start);
    visits.Show("read", start + milliseconds(900));
    visits.Show("passed", start + milliseconds(1100));
    visits.Show("last", start + milliseconds(1200));
    CHECK(RecentNotes(root) == Names{"read"});
    visits.Keep();
    CHECK(RecentNotes(root) == Names{"last", "read"});
  }
  for (int i = 0; i < 60; ++i) {
    mandua::RememberNote(root, std::to_string(i));
  }
  CHECK(RecentNotes(root).size() == 50);
  CHECK(RecentNotes(root).front() == "59");
}

TEST_CASE("finder: the preview is cut around what was found") {
  CHECK(mandua::PreviewSource("", 0).empty());
  CHECK(mandua::PreviewSource("a\nb", 3) == "a\nb");
  std::string text;
  for (int i = 0; i < 500; ++i) text += "line " + std::to_string(i) + "\n";
  const auto preview = mandua::PreviewSource(text, text.find("line 300"));
  CHECK(preview.starts_with("line 297\n"));
  CHECK(preview.size() < 1000);
  const std::string code = "```\n" + text + "```\n";
  CHECK(mandua::PreviewSource(code, code.find("line 300"))
            .starts_with("```\nline 297\n"));
  const std::string wide(20000, 'x');
  CHECK(mandua::PreviewSource(wide, 0).size() == 8192);
}

// Run by name; prints how long a key takes in a large folder.
TEST_CASE("finder speed", "[.speed]") {
  TemporaryDirectory temporary;
  mandua::Workspace notes(temporary.Path());
  std::mt19937 random(1);
  Names words;
  for (int i = 0; i < 4000; ++i) {
    std::string word;
    for (unsigned n = 2 + random() % 8; n > 0; --n) {
      word += "aeiourstlnmpcdgb"[random() % 16];
    }
    words.push_back(word);
  }
  const auto text = [&](int count) {
    std::string result;
    for (int i = 0; i < count; ++i) {
      result += words[random() % words.size()] + (i % 12 == 11 ? "\n" : " ");
    }
    return result;
  };
  for (int i = 0; i < 5000; ++i) {
    Write(
        notes,
        "folder " + std::to_string(i % 40) + "/" + text(3) + std::to_string(i),
        text(600));
  }
  // Files this new are read again every time.
  std::this_thread::sleep_for(std::chrono::milliseconds(2100));
  static_cast<void>(notes.Notes("anything"));
  const auto time = [](const std::string& what, const auto& action) {
    const auto start = std::chrono::steady_clock::now();
    action();
    const std::chrono::duration<double, std::milli> passed =
        std::chrono::steady_clock::now() - start;
    std::cout << what << ": " << passed.count() << " ms\n";
  };
  for (int i = 0; i < 2; ++i) {
    time("open", [&] {
      static_cast<void>(Finder(notes, "").Find(""));
    });
    Finder finder(notes, "");
    for (const std::string query :
         {"a", "ar", "ar", "co", "art", "arti s", "artis mon", "s t", "fo",
          "folder 1", "zz"}) {
      time("'" + query + "'", [&] {
        static_cast<void>(finder.Find(query));
      });
    }
  }
}
