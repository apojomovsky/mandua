#include "mandua/note_names.h"

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("notes with the same name are told apart by their folders") {
  using Names = std::vector<std::string>;
  using mandua::NamesApart;
  CHECK(NamesApart({}).empty());
  CHECK(NamesApart({"a/Plan", "Trip"}) == Names{"Plan", "Trip"});
  // The same note twice is not two.
  CHECK(NamesApart({"a/Plan", "a/Plan"}) == Names{"Plan", "Plan"});
  CHECK(NamesApart({"Notes", "work/Notes", "home/Notes", "work/Trip"}) ==
        Names{"Notes", "Notes — work", "Notes — home", "Trip"});
  CHECK(NamesApart({"a/x/Notes", "b/x/Notes", "a/y/Notes", "x/Notes"}) ==
        Names{"Notes — a/x", "Notes — b/x", "Notes — y", "Notes — x"});
}

TEST_CASE("marks follow a text whose middle was cut") {
  using Spans = std::vector<mandua::Span>;
  using mandua::CutMarks;
  const Spans marks{{0, 2}, {3, 12}, {15, 16}};
  CHECK(CutMarks(marks, {5, 10}, 1) == Spans{{0, 2}, {3, 5}, {6, 8}, {11, 12}});
  CHECK(CutMarks(marks, {1, 16}, 3) == Spans{{0, 1}});
  CHECK(CutMarks({{6, 9}}, {5, 10}, 1).empty());
}

TEST_CASE("a note is named by its first line that has words") {
  using mandua::NameFromText;
  const auto name = [](const char* text) {
    return NameFromText(text).name;
  };
  CHECK(name("Shopping list\nbread") == "Shopping list");
  CHECK(name("\n\n  \n---\n- [ ] \nTrip\n") == "Trip");
  CHECK(name("").empty());
  CHECK(name(" \n\t\n").empty());
  CHECK(name("- [ ] \n***\n...\n").empty());
  // As it reads, without marks.
  CHECK(name("## The **big** _plan_") == "The big plan");
  CHECK(name("- [x] Buy `milk`") == "Buy milk");
  CHECK(name("> 1. See [the page](https://example.org)") == "See the page");
  CHECK(name("About [[work/Garden|the garden]]") == "About the garden");
  CHECK(name("- [ ] Pay rent due:2027-01-31") == "Pay rent");
  CHECK(name("Mañana, ¿qué?\r\n") == "Mañana, ¿qué");
}

TEST_CASE("only a line with another after it is finished") {
  using mandua::NameFromText;
  CHECK_FALSE(NameFromText("").finished);
  CHECK_FALSE(NameFromText("Sho").finished);
  CHECK_FALSE(NameFromText("\n\nSho").finished);
  CHECK(NameFromText("Shopping\n").finished);
  CHECK_FALSE(NameFromText("- [ ] \n- [ ] br").finished);
}

TEST_CASE("the name that a text gives is one for every system") {
  const auto name = [](const std::string& text) {
    return mandua::NameFromText(text).name;
  };
  CHECK(name("and/or: \"this\" \\ <that>? a|b*") == "and or this that a b");
  CHECK(name("..hidden..") == "hidden");
  CHECK(name("Notes of C#") == "Notes of C#");
  CHECK(name("a\tb\x01 c") == "a b c");
  CHECK(name("con") == "con 1");
  CHECK(name("AUX.x") == "AUX x");
  CHECK(name("mandua~1") == "mandua 1");
  // It would pass for a version of another one.
  CHECK(name("Plan-conflict") == "Plan conflict");
  CHECK(name("Plan-conflict-2") == "Plan-conflict 2");
}

TEST_CASE("a long first line gives a short name") {
  const auto name = [](const std::string& text) {
    return mandua::NameFromText(text).name;
  };
  std::string words;
  for (int i = 0; i < 30; ++i) words += "word ";
  CHECK(name(words) == words.substr(0, 59));
  CHECK(name(std::string(100, 'x')) == std::string(60, 'x'));
  CHECK(name(std::string(60, 'x')) == std::string(60, 'x'));
  // An accent written apart stays with its letter, and letters are whole.
  std::string accents;
  for (int i = 0; i < 70; ++i) accents += "e\u0301";
  CHECK(name(accents) == accents.substr(0, std::size_t{60} * 3));
  std::string wide;
  for (int i = 0; i < 70; ++i) wide += "\U00020000";
  CHECK(name(wide) == wide.substr(0, 180));
}
