#include "mandua/merge.h"

#include <catch2/catch_test_macros.hpp>

using mandua::MergeLines;

TEST_CASE("edits to different lines are combined") {
  CHECK(MergeLines("a\nb\nc\n", "A\nb\nc\n", "a\nb\nC\n") == "A\nb\nC\n");
  CHECK(MergeLines("a\nb\n", "A\nb\n", "a\nb\nc\n") == "A\nb\nc\n");
  CHECK(MergeLines("a\nb\nc\n", "b\nc\n", "a\nb\nc\nd\n") == "b\nc\nd\n");
  CHECK(MergeLines("a\r\nb\r\n", "x\r\na\r\nb\r\n", "a\r\nB\r\n") ==
        "x\r\na\r\nB\r\n");
}

TEST_CASE("one-sided and identical edits apply once") {
  CHECK(MergeLines("a\n", "a\n", "b\n") == "b\n");
  CHECK(MergeLines("a\n", "b\n", "a\n") == "b\n");
  CHECK(MergeLines("a\n", "b\n", "b\n") == "b\n");
  CHECK(MergeLines("", "new\n", "new\n") == "new\n");
  CHECK(MergeLines("a\nb\nc\n", "A\nb\nc\n", "A\nb\nC\n") == "A\nb\nC\n");
}

TEST_CASE("overlapping edits do not merge") {
  CHECK_FALSE(MergeLines("a\n", "b\n", "c\n"));
  CHECK_FALSE(MergeLines("a\nb\nc\n", "x\nc\n", "a\ny\nc\n"));
  // Both sides appended at the same place: the order would be a guess.
  CHECK_FALSE(MergeLines("a\n", "a\nb\n", "a\nc\n"));
  CHECK_FALSE(MergeLines("", "one\n", "two\n"));
  CHECK_FALSE(MergeLines("a\nb\nc\n", "a\nc\n", "a\nB\nc\n"));
}
