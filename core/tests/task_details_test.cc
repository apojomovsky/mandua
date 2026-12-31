#include "mandua/task_details.h"

#include <optional>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

namespace mandua {
namespace {

constexpr std::string_view kNote =
    "# House\n"
    "\n"
    "- [ ] Paint the door due:2027-01-08 at:09:00\n"
    "  Ask Ana for the colour.\n"
    "\n"
    "    code\n"
    "  - [x] Buy paint\n"
    "    two tins\n"
    "    - [ ] and a brush\n"
    "  - [ ] Sand it\n"
    "- [ ] Other\n";

constexpr std::string_view kLine =
    "- [ ] Paint the door due:2027-01-08 at:09:00";

TaskDetails Open(std::string_view source, std::size_t line,
                 std::string_view text) {
  auto details = ReadDetails(source, line, text);
  REQUIRE(details);
  return *details;
}

// The note after a change, or nothing if it was refused.
std::optional<std::string> After(std::string_view source,
                                 const TaskDetails& seen,
                                 const DetailChange& change) {
  const auto edit = ChangeDetails(source, seen, change, *ReadDay("2026-12-31"));
  if (!edit) return std::nullopt;
  std::string after(source);
  const auto& [begin, end, text, from, to] = edit->edit;
  return after.replace(begin, end - begin, text);
}

std::string With(std::string_view source, std::string_view from,
                 std::string_view to) {
  std::string after(source);
  return after.replace(after.find(from), from.size(), to);
}

}  // namespace

TEST_CASE("details: a task has its text, its note and its steps") {
  const auto task = Open(kNote, 3, kLine);
  CHECK(task.text == "Paint the door");
  CHECK(task.note == "Ask Ana for the colour.\n\n  code");
  REQUIRE(task.steps.size() == 2);
  CHECK(task.steps[0] == TaskStep{"Buy paint", true});
  CHECK(task.steps[1] == TaskStep{"Sand it", false});
  CHECK(task.more);
  const auto other = Open(kNote, 11, "- [ ] Other");
  CHECK(other.text == "Other");
  CHECK(other.note.empty());
  CHECK(other.steps.empty());
  CHECK_FALSE(other.more);
  CHECK_FALSE(ReadDetails(kNote, 3, "- [ ] Not there"));
}

TEST_CASE("details: each change leaves the rest as it was") {
  const auto task = Open(kNote, 3, kLine);
  CHECK(After(kNote, task, {DetailChange::Kind::kText, "Paint\nit all"}) ==
        With(kNote, "Paint the door", "Paint it all"));
  CHECK(After(kNote, task, {DetailChange::Kind::kNote, "One\n\ntwo\n"}) ==
        With(kNote, "  Ask Ana for the colour.\n\n    code\n",
             "  One\n\n  two\n"));
  CHECK(After(kNote, task, {DetailChange::Kind::kNote, " \n"}) ==
        With(kNote, "  Ask Ana for the colour.\n\n    code\n", ""));
  CHECK(After(kNote, task, {DetailChange::Kind::kTick, "", 0}) ==
        With(kNote, "[x] Buy", "[ ] Buy"));
  CHECK(After(kNote, task, {DetailChange::Kind::kStep, "Buy blue paint", 0}) ==
        With(kNote, "Buy paint", "Buy blue paint"));
  CHECK(After(kNote, task, {DetailChange::Kind::kStep, "", 0}) ==
        With(kNote, "  - [x] Buy paint\n    two tins\n    - [ ] and a brush\n",
             ""));
  CHECK(After(kNote, task, {DetailChange::Kind::kStep, "Second coat", 2}) ==
        With(kNote, "  - [ ] Sand it\n",
             "  - [ ] Sand it\n  - [ ] Second coat\n"));
  // What says nothing changes nothing.
  CHECK(After(kNote, task, {DetailChange::Kind::kText, " "}) == kNote);
  CHECK(After(kNote, task, {DetailChange::Kind::kStep, " ", 2}) == kNote);
  CHECK(After(kNote, task, {DetailChange::Kind::kNote, task.note}) == kNote);
}

TEST_CASE("details: a task without anything below gets a note and steps") {
  const std::string bare = "- [ ] One\n- [ ] Two";
  const auto task = Open(bare, 2, "- [ ] Two");
  const auto noted = After(bare, task, {DetailChange::Kind::kNote, "Why"});
  CHECK(noted == bare + "\n  Why");
  CHECK(After(*noted, Open(*noted, 2, "- [ ] Two"),
              {DetailChange::Kind::kStep, "First", 0}) ==
        bare + "\n  Why\n  - [ ] First");
  const auto first = Open(bare, 1, "- [ ] One");
  CHECK(After(bare, first, {DetailChange::Kind::kStep, "Begin", 0}) ==
        "- [ ] One\n  - [ ] Begin\n- [ ] Two");
}

TEST_CASE("details: line ends, tabs and numbers stay as they are") {
  const std::string source =
      "1. [ ] One\r\n\tnote\r\n\t- [ ] step\r\n2. [ ] Two\r\n";
  const auto task = Open(source, 1, "1. [ ] One");
  CHECK(task.note == "note");
  CHECK(After(source, task, {DetailChange::Kind::kNote, "a\nb"}) ==
        With(source, "\tnote\r\n", "\ta\r\n\tb\r\n"));
  CHECK(After(source, task, {DetailChange::Kind::kStep, "more", 1}) ==
        With(source, "\t- [ ] step\r\n", "\t- [ ] step\r\n\t- [ ] more\r\n"));
  const auto two = Open(source, 4, "2. [ ] Two");
  CHECK(After(source, two, {DetailChange::Kind::kStep, "x", 0}) ==
        source + "   - [ ] x\r\n");
}

TEST_CASE("details: code that looks like a step is part of the note") {
  const std::string source = "- [ ] One\n  ```\n  - [ ] no step\n  ```\n";
  const auto task = Open(source, 1, "- [ ] One");
  CHECK(task.steps.empty());
  CHECK(task.note == "```\n- [ ] no step\n```");
}

TEST_CASE("details: what changed meanwhile is not written over") {
  const auto task = Open(kNote, 3, kLine);
  const DetailChange change{DetailChange::Kind::kNote, "Mine"};
  CHECK_FALSE(After(With(kNote, "Ana", "Eva"), task, change));
  CHECK_FALSE(After(With(kNote, "[ ] Sand", "[x] Sand"), task, change));
  // Elsewhere in the note it does not matter, and it may have moved.
  const auto moved = "New\n\n" + With(kNote, "Other", "Another");
  CHECK(After(moved, task, {DetailChange::Kind::kTick, "", 1}) ==
        With(moved, "[ ] Sand", "[x] Sand"));
}

TEST_CASE("details: the date stays with the text, wherever it is") {
  const std::string source = "- [ ] Call due:2027-01-08 every:week the bank\n";
  const auto task = Open(source, 1, source.substr(0, source.size() - 1));
  CHECK(task.text == "Call the bank");
  CHECK(After(source, task, {DetailChange::Kind::kText, "Call Ana"}) ==
        "- [ ] Call Ana due:2027-01-08 every:week\n");
  CHECK(After(source, task, {DetailChange::Kind::kText, "Call the bank"}) ==
        source);
}

}  // namespace mandua
