#include "mandua/format.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

namespace {

using mandua::markdown::ApplyFormat;
using mandua::markdown::ContinueLine;
using mandua::markdown::Format;
using mandua::markdown::FormatsAt;
using mandua::markdown::TextEdit;
using mandua::markdown::TextStyleAt;

// In these texts `{` and `}` surround the selection, and `|` is the cursor.
struct Marked {
  std::string text;
  std::size_t begin = 0;
  std::size_t end = 0;
};

Marked Read(std::string text) {
  Marked marked;
  const auto cursor = text.find('|');
  if (cursor != std::string::npos) {
    text.erase(cursor, 1);
    marked.begin = marked.end = cursor;
  } else {
    marked.begin = text.find('{');
    text.erase(marked.begin, 1);
    marked.end = text.find('}');
    text.erase(marked.end, 1);
  }
  marked.text = text;
  return marked;
}

std::string Show(const Marked& before, const std::optional<TextEdit>& edit) {
  if (!edit) return "nothing";
  std::string text = before.text;
  text.replace(edit->begin, edit->end - edit->begin, edit->text);
  if (edit->selection_begin == edit->selection_end) {
    return text.insert(edit->selection_begin, "|");
  }
  text.insert(edit->selection_end, "}");
  return text.insert(edit->selection_begin, "{");
}

std::string Apply(Format format, const std::string& text) {
  const Marked marked = Read(text);
  return Show(marked,
              ApplyFormat(format, marked.text, marked.begin, marked.end));
}

std::string Enter(const std::string& text) {
  const Marked marked = Read(text);
  return Show(marked, ContinueLine(marked.text, marked.begin));
}

}  // namespace

TEST_CASE("Bold and italic wrap a selection and unwrap it again") {
  CHECK(Apply(Format::kBold, "a {b c} d") == "a **{b c}** d");
  CHECK(Apply(Format::kBold, "a **{b c}** d") == "a {b c} d");
  CHECK(Apply(Format::kBold, "a {**b c**} d") == "a {b c} d");
  CHECK(Apply(Format::kBold, "a __{b}__ d") == "a {b} d");
  CHECK(Apply(Format::kItalic, "a {b} d") == "a *{b}* d");
  CHECK(Apply(Format::kItalic, "a *{b}* d") == "a {b} d");
  CHECK(Apply(Format::kItalic, "a **{b}** d") == "a ***{b}*** d");
  CHECK(Apply(Format::kBold, "a ***{b}*** d") == "a *{b}* d");
  CHECK(Apply(Format::kItalic, "a ***{b}*** d") == "a **{b}** d");
}

TEST_CASE("Emphasis leaves surrounding blanks out") {
  CHECK(Apply(Format::kBold, "a{ b }c") == "a **{b}** c");
  CHECK(Apply(Format::kBold, "a{  }c") == "nothing");
}

TEST_CASE("Emphasis without a selection takes the word at the cursor") {
  CHECK(Apply(Format::kBold, "one tw|o") == "one **tw|o**");
  CHECK(Apply(Format::kBold, "one two|") == "one **two|**");
  CHECK(Apply(Format::kBold, "one **tw|o**") == "one tw|o");
  CHECK(Apply(Format::kBold, "mandu\xC3\xA1|") == "**mandu\xC3\xA1|**");
  CHECK(Apply(Format::kBold, "a | b") == "a **|** b");
  CHECK(Apply(Format::kBold, "a **|** b") == "a | b");
  CHECK(Apply(Format::kBold, "|") == "**|**");
}

TEST_CASE("Part of an emphasis removes all of it") {
  CHECK(Apply(Format::kBold, "a **b {c} d** e") == "a b {c} d e");
  // Mixed emphasis cannot be told apart safely, so it is left alone.
  CHECK(Apply(Format::kBold, "**a {b} *c***") == "nothing");
}

TEST_CASE("Emphasis over several lines goes inside their marks") {
  CHECK(Apply(Format::kBold, "{- one\n\n- two}") == "- **{one**\n\n- **two}**");
}

TEST_CASE("Code is inline within a line and fenced across several") {
  CHECK(Apply(Format::kCode, "run {make} now") == "run `{make}` now");
  CHECK(Apply(Format::kCode, "run `{make}` now") == "run {make} now");
  CHECK(Apply(Format::kCode, "run {a`b} now") == "run ``{a`b}`` now");
  CHECK(Apply(Format::kCode, "x\n{one\ntwo}\ny") ==
        "x\n```\n{one\ntwo}\n```\ny");
  CHECK(Apply(Format::kCode, "x\n```\n{one\ntwo}\n```\ny") ==
        "x\n{one\ntwo}\ny");
  CHECK(Apply(Format::kCode, "{one\r\ntwo}\r\n") ==
        "```\r\n{one\r\ntwo}\r\n```\r\n");
}

TEST_CASE("Links take text or an address") {
  CHECK(Apply(Format::kLink, "see {map} now") == "see [map](|) now");
  CHECK(Apply(Format::kLink, "see {https://a.org} now") ==
        "see [|](https://a.org) now");
  CHECK(Apply(Format::kLink, "see | now") == "see [|]() now");
  CHECK(Apply(Format::kLink, "see [{map}](https://a.org) now") ==
        "see {map} now");
  CHECK(Apply(Format::kLink, "see [[ma|p]] now") == "nothing");
}

TEST_CASE("Headings replace each other and toggle") {
  CHECK(Apply(Format::kTitle, "Tr|ip") == "# Tr|ip");
  CHECK(Apply(Format::kTitle, "|") == "# |");
  CHECK(Apply(Format::kSubtitle, "# Tr|ip") == "## Tr|ip");
  CHECK(Apply(Format::kSubtitle, "## Tr|ip") == "Tr|ip");
  CHECK(Apply(Format::kText, "### Tr|ip") == "Tr|ip");
  CHECK(Apply(Format::kText, "Tr|ip") == "nothing");
  CHECK(Apply(Format::kSection, "- Tr|ip") == "### Tr|ip");
  // A cursor inside the marks moves to the text.
  CHECK(Apply(Format::kText, "#|# Trip") == "|Trip");
}

TEST_CASE("Lists mark every selected line that has text") {
  CHECK(Apply(Format::kBullets, "{one\n\ntwo}") == "- {one\n\n- two}");
  CHECK(Apply(Format::kBullets, "- {one\n- two}") == "{one\ntwo}");
  CHECK(Apply(Format::kBullets, "- {one\ntwo}") == "- {one\n- two}");
  CHECK(Apply(Format::kTasks, "- {one\n- two}") == "- [ ] {one\n- [ ] two}");
  CHECK(Apply(Format::kTasks, "- [x] o|ne") == "o|ne");
  CHECK(Apply(Format::kBullets, "- [x] o|ne") == "- o|ne");
  CHECK(Apply(Format::kNumbers, "{a\nb\nc}") == "1. {a\n2. b\n3. c}");
  CHECK(Apply(Format::kNumbers, "1. a\nb|") == "1. a\n2. b|");
  CHECK(Apply(Format::kBullets, "  o|ne") == "  - o|ne");
  CHECK(Apply(Format::kBullets, "> o|ne") == "> - o|ne");
  // Ending at the start of a line does not include that line.
  CHECK(Apply(Format::kBullets, "{one\n}two") == "- {one\n}two");
}

TEST_CASE("Quotes nest the other marks") {
  CHECK(Apply(Format::kQuote, "{one\n\n- two}") == "> {one\n> \n> - two}");
  CHECK(Apply(Format::kQuote, "> {one\n> two}") == "{one\ntwo}");
}

TEST_CASE("A new line continues lists and quotes") {
  CHECK(Enter("- one|") == "- one\n- |");
  CHECK(Enter("  * one|") == "  * one\n  * |");
  CHECK(Enter("- [x] one|") == "- [x] one\n- [ ] |");
  CHECK(Enter("> one|") == "> one\n> |");
  CHECK(Enter("> - one|") == "> - one\n> - |");
  CHECK(Enter("- on|e") == "- on\n- |e");
  CHECK(Enter("- one|\r\n") == "- one\r\n- |\r\n");
}

TEST_CASE("A new line renumbers the items below") {
  CHECK(Enter("9. a|\n10. b\n   - x\n11. c\n\n12. d") ==
        "9. a\n10. |\n11. b\n   - x\n12. c\n\n12. d");
  CHECK(Enter("1. a|\n1. b") == "1. a\n2. |\n1. b");
  CHECK(Enter("3) a|") == "3) a\n4) |");
}

TEST_CASE("A new line in an empty item ends the list") {
  // A blank line is left, so what is written next is not part of it.
  CHECK(Enter("- one\n- |") == "- one\n\n|");
  CHECK(Enter("- [ ] |") == "\n|");
  CHECK(Enter("> |") == "\n|");
  CHECK(Enter("> one\n> |") == "> one\n\n|");
  CHECK(Enter("> - |") == "> \n> |");
  CHECK(Enter("> - one\n> - |") == "> - one\n> \n> |");
  CHECK(Enter("> - one\n> - |\n") == "> - one\n> \n> |\n");
  CHECK(Enter("- one\r\n- |") == "- one\r\n\r\n|");
  CHECK(Enter("> one\r\n> |") == "> one\r\n\r\n|");
  CHECK(Enter("> - one\r\n> - |") == "> - one\r\n> \r\n> |");
  // Between items the written line has a line of its own, and at the end
  // of a note that already ends in a line end no second blank is added.
  CHECK(Enter("- one\n- |\n- three") == "- one\n\n|\n- three");
  CHECK(Enter("- one\n- |\n") == "- one\n\n|");
}

TEST_CASE("Other new lines are ordinary") {
  CHECK(Enter("one|") == "nothing");
  CHECK(Enter("# one|") == "nothing");
  CHECK(Enter("|- one") == "nothing");
  CHECK(Enter("```\n- one|\n```") == "nothing");
  CHECK(Enter("|") == "nothing");
}

TEST_CASE("The text style of a line is known") {
  const std::string text = "# a\n## b\n#### c\nd\n#e";
  CHECK(TextStyleAt(text, 0) == Format::kTitle);
  CHECK(TextStyleAt(text, 3) == Format::kTitle);
  CHECK(TextStyleAt(text, 5) == Format::kSubtitle);
  CHECK(TextStyleAt(text, 12) == Format::kSection);
  CHECK(TextStyleAt(text, 16) == Format::kText);
  CHECK(TextStyleAt(text, text.size()) == Format::kText);
  CHECK(TextStyleAt("", 0) == Format::kText);
}

TEST_CASE("The formats that are on are known") {
  const auto on = [](const std::string& marked) {
    const Marked at = Read(marked);
    return FormatsAt(at.text, mandua::markdown::ViewLive(at.text), at.begin,
                     at.end);
  };
  using Formats = std::vector<Format>;
  CHECK(on("|").empty());
  CHECK(on("pl|ain").empty());
  CHECK(on("- it|em") == Formats{Format::kBullets});
  CHECK(on("- [ ] **bo|ld**") == Formats{Format::kTasks, Format::kBold});
  CHECK(on("> 1. *it|alic*") ==
        Formats{Format::kNumbers, Format::kQuote, Format::kItalic});
  CHECK(on("**two |words**") == Formats{Format::kBold});
  CHECK(on("**two | words**") == Formats{Format::kBold});
  CHECK(on("**|**") == Formats{Format::kBold});
  CHECK(on("`co|de`") == Formats{Format::kCode});
  CHECK(on("[si|te](https://a.org)") == Formats{Format::kLink});
  CHECK(on("**bold** pl|ain").empty());
  CHECK(on("**bold**|").empty());
  // All of what is selected has to have it, as then it would be removed.
  CHECK(on("{**bold**}") == Formats{Format::kBold});
  CHECK(on("{**bold** plain}").empty());
  CHECK(on("{- a\n\n- b}") == Formats{Format::kBullets});
  CHECK(on("{- a\nb}").empty());
}

TEST_CASE("Formatting any selection of any text is safe") {
  const std::string text =
      "# a\r\n> - [x] **b** `c`\n1. *d* [e](f)\n\n```\ng\n```\n***\n- ";
  const auto view = mandua::markdown::ViewLive(text);
  for (std::size_t begin = 0; begin <= text.size(); ++begin) {
    CHECK_NOTHROW(ContinueLine(text, begin));
    for (std::size_t end = begin; end <= text.size(); ++end) {
      CHECK_NOTHROW(FormatsAt(text, view, begin, end));
      for (int format = 0; format <= static_cast<int>(Format::kLink);
           ++format) {
        const auto edit =
            ApplyFormat(static_cast<Format>(format), text, begin, end);
        if (!edit) continue;
        REQUIRE(edit->begin <= edit->end);
        REQUIRE(edit->end <= text.size());
        REQUIRE(edit->selection_begin <= edit->selection_end);
        REQUIRE(edit->selection_end <=
                text.size() - (edit->end - edit->begin) + edit->text.size());
      }
    }
  }
}

TEST_CASE("format: the change between two texts is the smallest") {
  using mandua::markdown::EditBetween;
  const auto edit = EditBetween("one two three", "one 2 three", 13);
  CHECK(edit.begin == 4);
  CHECK(edit.end == 7);
  CHECK(edit.text == "2");
  CHECK(edit.selection_end == 11);
  // Letters of several bytes are changed whole.
  const auto letter = EditBetween("a\xc3\xb1", "a\xc3\xa1", 1);
  CHECK(letter.begin == 1);
  CHECK(letter.end == 3);
  CHECK(letter.text == "\xc3\xa1");
  CHECK(letter.selection_end == 1);
  const std::string texts[] = {"",
                               "a",
                               "aa",
                               "aba",
                               "\xc3\xb1"
                               "a",
                               "b\xc3\xb1"};
  for (const auto& before : texts) {
    for (const auto& after : texts) {
      auto text = before;
      const auto change = EditBetween(before, after, before.size());
      text.replace(change.begin, change.end - change.begin, change.text);
      CHECK(text == after);
      CHECK(change.selection_end == after.size());
    }
  }
}
