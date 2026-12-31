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
