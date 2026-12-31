#include <cstddef>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/format.h"
#include "mandua/live_view.h"
#include "mandua/markdown.h"

namespace mandua::markdown {
namespace {

// Moves what is between bars, or where the only bar is.
std::string Move(std::string text, bool in) {
  const auto begin = text.find('|');
  text.erase(begin, 1);
  auto end = text.find('|');
  if (end == std::string::npos) {
    end = begin;
  } else {
    text.erase(end, 1);
  }
  const auto edit = MoveItems(text, begin, end, in);
  if (!edit) return "nothing";
  text.replace(edit->begin, edit->end - edit->begin, edit->text);
  text.insert(edit->selection_end, "|");
  if (begin != end) text.insert(edit->selection_begin, "|");
  // Nothing may have become code.
  std::string plain = text;
  std::erase(plain, '|');
  for (const auto& byte : ViewLive(plain).bytes) {
    CHECK(byte.look != Look::kCodeBlock);
  }
  return text;
}

std::string In(const std::string& text) {
  return Move(text, true);
}

std::string Out(const std::string& text) {
  return Move(text, false);
}

TEST_CASE("items: one moves in below the one before it, and back") {
  CHECK(In("- a\n- b|\n") == "- a\n  - b|\n");
  CHECK(In("- a\n- |b") == "- a\n  - |b");
  CHECK(Out("- a\n  - b|\n") == "- a\n- b|\n");
  CHECK(In("- [ ] a\n- [x] b|") == "- [ ] a\n  - [x] b|");
  CHECK(In("- a\r\n- b|\r\n- c\r\n") == "- a\r\n  - b|\r\n- c\r\n");
  CHECK(In("> - a\n> - b|") == "> - a\n>   - b|");
  // It goes beside those that are there already.
  CHECK(In("- a\n   - b\n- c|") == "- a\n   - b\n   - c|");
}

TEST_CASE("items: what cannot move stays as it is") {
  CHECK(In("- a|\n- b") == "nothing");
  CHECK(In("- a\n  - b|") == "nothing");
  CHECK(Out("- a|") == "nothing");
  CHECK(In("text|") == "nothing");
  CHECK(In("|- a\n- b\n- c|") == "nothing");
  CHECK(HasItems("- a", 3, 3));
  CHECK(HasItems("text\n\n- a\n- b", 0, 13));
  CHECK_FALSE(HasItems("text", 4, 4));
  CHECK_FALSE(HasItems("- a\n\ntext", 9, 9));
  // In code of an item, a tab is a tab.
  CHECK_FALSE(HasItems("- a\n  ```\n  - b\n  ```\n", 14, 14));
  CHECK_FALSE(HasItems("", 0, 0));
}

TEST_CASE("items: what is below one goes with it") {
  CHECK(In("- a\n- b|\n  more\n\n  - c\n    - d\n- e") ==
        "- a\n  - b|\n    more\n\n    - c\n      - d\n- e");
  CHECK(Out("- a\n  - b|\n    more\n    - c\n") ==
        "- a\n- b|\n  more\n  - c\n");
  // Those after it are below it, as they do not move.
  CHECK(Out("- a\n  - b|\n  - c\n- d") == "- a\n- b|\n  - c\n- d");
}

TEST_CASE("items: numbers count again") {
  CHECK(In("1. a\n2. b|\n3. c\n4. d") == "1. a\n   1. b|\n2. c\n3. d");
  CHECK(In("1. a\n   1. b\n2. c|\n3. d") == "1. a\n   1. b\n   2. c|\n2. d");
  CHECK(Out("1. a\n   1. b|\n2. c") == "1. a\n2. b|\n3. c");
  // All with the same number is a way to write them too.
  CHECK(In("1. a\n1. b\n1. c|\n1. d") == "1. a\n1. b\n   1. c|\n1. d");
  // A longer number has its text further in.
  CHECK(Out("8. a\n   1. b|\n9. c\n   - d") == "8. a\n9. b|\n10. c\n    - d");
}

TEST_CASE("items: several move together") {
  CHECK(In("- a\n|- b\n- c|\n- d") == "- a\n|  - b\n  - c|\n- d");
  CHECK(Out("- a\n|  - b\n  - c|\n  - d") == "- a\n|- b\n- c|\n  - d");
  // One below another chosen one moves only with it.
  CHECK(In("- a\n|- b\n  - c|") == "- a\n|  - b\n    - c|");
  // Text after a list, or between two, stays.
  CHECK(In("- a\n- b|\nend") == "- a\n  - b|\nend");
  CHECK_FALSE(HasItems("- a\nend", 7, 7));
  CHECK(In("- a\n|- b\n\ntext\n\n- c\n- d|") ==
        "- a\n|  - b\n\ntext\n\n- c\n- d|");
}

TEST_CASE("items: tabs stay tabs") {
  CHECK(In("- a\n\t- b\n\t- c|") == "- a\n\t- b\n\t\t- c|");
  CHECK(Out("- a\n\t- b|\n\t\t- c") == "- a\n- b|\n\t- c");
}

TEST_CASE("items: code in one keeps its own blanks") {
  const std::string source = "- a\n- b\n  ```\n      deep\n  ```\n";
  const auto edit = MoveItems(source, 6, 6, true);
  REQUIRE(edit);
  std::string text = source;
  text.replace(edit->begin, edit->end - edit->begin, edit->text);
  CHECK(text == "- a\n  - b\n    ```\n        deep\n    ```\n");
}

TEST_CASE("items: erasing where the text begins takes the mark away") {
  const auto erase = [](std::string text) {
    const auto at = text.find('|');
    text.erase(at, 1);
    const auto edit = EraseMark(text, at);
    if (!edit) return std::string("nothing");
    text.replace(edit->begin, edit->end - edit->begin, edit->text);
    return text.insert(edit->selection_end, "|");
  };
  CHECK(erase("- a\n- |b") == "- a\n|b");
  CHECK(erase("- [ ] |b") == "|b");
  CHECK(erase("12. |b\n") == "|b\n");
  CHECK(erase("- a\n  - |b") == "- a\n  |b");
  CHECK(erase("> - |b") == "> |b");
  CHECK(erase("- b|") == "nothing");
  // Before it too, instead of joining it to the line above.
  CHECK(erase("- a\n|- b") == "- a\n|b");
  CHECK(erase("- [ |] b") == "nothing");
  CHECK(erase("text|") == "nothing");
  CHECK(erase("```\n- |b\n```") == "nothing");
}

// How deep each word is.
void Depths(const std::vector<Block>& blocks, int depth,
            std::vector<int>& depths) {
  for (const Block& block : blocks) {
    for (const Span& span : block.spans) {
      for (auto at = span.text.find("word"); at != std::string::npos;
           at = span.text.find("word", at + 1)) {
        depths.push_back(depth);
      }
    }
    Depths(block.children, depth + (block.kind == Kind::kList ? 1 : 0), depths);
  }
}

TEST_CASE("items: any list keeps its words, and nothing else changes level") {
  std::mt19937 random(7);
  const auto below = [&random](int most) {
    return static_cast<int>(random() % static_cast<unsigned>(most));
  };
  int moved = 0;
  for (int round = 0; round < 3000; ++round) {
    // A list as people write them, with each item in reach of the one before.
    std::string text;
    std::vector<std::size_t> open{0};
    std::vector<std::size_t> starts;
    const bool blanks = below(4) == 0;
    const int count = 2 + below(8);
    for (int i = 0; i < count; ++i) {
      open.resize(
          1 + static_cast<std::size_t>(below(static_cast<int>(open.size()))));
      const std::string lead(open.back(), ' ');
      // Only a list that begins with 1 can follow text.
      const std::string mark = below(3) == 0 ? "1. " : "- ";
      starts.push_back(text.size() + lead.size() + mark.size());
      text += lead + mark + "word\n";
      open.push_back(lead.size() + mark.size());
      if (blanks && below(3) == 0) {
        text += "\n" + std::string(open.back(), ' ') + "word\n";
      }
    }
    const auto from = starts[static_cast<std::size_t>(below(count))];
    const auto to = below(2) == 0 ? from : starts.back();
    const bool in = below(2) == 0;
    const auto edit = MoveItems(text, from, to, in);
    if (!edit) continue;
    ++moved;
    std::string after = text;
    after.replace(edit->begin, edit->end - edit->begin, edit->text);
    CAPTURE(text, after, from, to, in);
    for (const auto& byte : ViewLive(after).bytes) {
      REQUIRE(byte.look != Look::kCodeBlock);
    }
    std::vector<int> old_depths;
    std::vector<int> new_depths;
    Depths(Parse(text), 0, old_depths);
    Depths(Parse(after), 0, new_depths);
    REQUIRE(old_depths.size() == new_depths.size());
    bool some = false;
    for (std::size_t i = 0; i < old_depths.size(); ++i) {
      const int by = new_depths[i] - old_depths[i];
      some = some || by != 0;
      REQUIRE((by == 0 || by == (in ? 1 : -1)));
    }
    REQUIRE(some);
    REQUIRE(HasItems(after, edit->selection_begin, edit->selection_end));
  }
  CHECK(moved > 1000);
}

}  // namespace
}  // namespace mandua::markdown
