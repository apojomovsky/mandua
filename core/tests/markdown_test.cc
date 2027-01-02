#include "mandua/markdown.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

using mandua::markdown::Kind;
using mandua::markdown::LinkedPath;
using mandua::markdown::Parse;
using mandua::markdown::ToHtml;

namespace {

std::string Html(const std::string& source) {
  return ToHtml(Parse(source), {});
}

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

}  // namespace

TEST_CASE("markdown is read into blocks and formatted spans") {
  const auto blocks = Parse(
      "## Plan\n\nsome **bold** and [a link](other.md)\nnext line\n\n"
      "- [x] done\n- [ ] open\n  - nested\n\n```\na < b\n  c\n```\n");
  REQUIRE(blocks.size() == 4);
  REQUIRE(blocks[0].kind == Kind::kHeading);
  REQUIRE(blocks[0].level == 2);
  REQUIRE(blocks[0].spans.at(0).text == "Plan");

  const auto& text = blocks[1].spans;
  REQUIRE(text.at(1).text == "bold");
  REQUIRE(text.at(1).bold);
  REQUIRE(text.at(3).link == "other.md");

  REQUIRE(blocks[2].kind == Kind::kList);
  REQUIRE(blocks[2].children.at(0).task == true);
  REQUIRE(blocks[2].children.at(1).task == false);
  REQUIRE(blocks[2].children.at(1).children.at(0).kind == Kind::kList);

  REQUIRE(blocks[3].kind == Kind::kCode);
  REQUIRE(blocks[3].spans.at(0).text == "a < b\n  c");
}

TEST_CASE("tables keep their header and cells") {
  const auto blocks = Parse("| a | b |\n|---|---|\n| 1 | 2 |\n");
  REQUIRE(blocks.at(0).kind == Kind::kTable);
  REQUIRE(blocks[0].children.size() == 2);
  REQUIRE(blocks[0].children[0].header);
  REQUIRE(blocks[0].children[1].children.at(1).spans.at(0).text == "2");
}

TEST_CASE("a note cannot inject markup into the preview") {
  const auto html = Html(
      "<script>alert(1)</script>\n\n`<b>`\n\n"
      "[x](\"><img src=/etc/passwd>)\n\n![y](/etc/passwd)\n");
  REQUIRE_FALSE(Contains(html, "<script"));
  REQUIRE_FALSE(Contains(html, "<img"));
  REQUIRE(Contains(html, "&lt;script&gt;"));
  REQUIRE(Contains(html, "&lt;b&gt;"));
}

TEST_CASE("entities are decoded") {
  const auto blocks = Parse("a &amp; b &#241; &unknown;\n");
  std::string text;
  for (const auto& span : blocks.at(0).spans) text += span.text;
  REQUIRE(text == "a & b ñ &unknown;");
}

TEST_CASE("images are shown only when they can be found") {
  mandua::markdown::HtmlStyle style;
  style.image = [](std::string_view source) {
    return source == "cat.png" ? std::optional<mandua::markdown::Image>(
                                     {"file:/notes/cat.png", 300})
                               : std::nullopt;
  };
  const auto html =
      ToHtml(Parse("![a cat](cat.png) ![a dog](dog.png)\n"), style);
  REQUIRE(Contains(html, "<img src=\"file:/notes/cat.png\" width=\"300\""));
  REQUIRE(Contains(html, "[image: a dog]"));
}

TEST_CASE("links stay inside the notes") {
  REQUIRE(LinkedPath("work/Plan", "Other.md") == "work/Other.md");
  REQUIRE(LinkedPath("work/Plan", "../My%20note.md#part") == "My note.md");
  REQUIRE(LinkedPath("Plan", "img/cat.png") == "img/cat.png");
  for (const char* target :
       {"", "#part", "https://example.org", "mailto:a@example.org",
        "/etc/passwd", "../../secret", "%2e%2e/%2e%2e/secret",
        ".mandua/sync.sqlite", "a/.hidden", "a\\b", "bad%00name"}) {
    REQUIRE_FALSE(LinkedPath("work/Plan", target));
  }
  // What is written with percents cannot be what no note may be called.
  REQUIRE_FALSE(LinkedPath("Plan", "a%7f.md"));
  REQUIRE_FALSE(LinkedPath("Plan", "a%ff.md"));
#ifdef _WIN32
  // It would be another disk, and not a folder of the notes.
  REQUIRE_FALSE(LinkedPath("Plan", "C%3A/secret.png"));
  REQUIRE_FALSE(LinkedPath("work/Plan", "../C%3A/secret.png"));
#endif
}

TEST_CASE("the preview avoids layouts the viewer draws badly") {
  // A paragraph tag would push the text below its list marker.
  REQUIRE_FALSE(Contains(Html("- one\n\n- two\n"), "<p>one"));
  REQUIRE_FALSE(Contains(Html("> quoted\n"), "<p>quoted"));
  REQUIRE(Contains(Html("```\na\n\tb c\n```\n"),
                   "a<br>&nbsp;&nbsp;&nbsp;&nbsp;b&nbsp;c"));
  REQUIRE(Contains(Html("~~gone~~\n"), "<del>gone</del>"));
}

TEST_CASE("the text of a finished task is struck through") {
  const auto html = Html(
      "- [x] a [b](b.md)\n  - [ ] c\n  - d\n- [x] e\n\n  ```\n  f\n  ```\n");
  const std::string muted = "<font color=\"#666666\">";
  CHECK(Contains(html, muted + "<del>a </del></font>"));
  CHECK(Contains(html, muted + "<a href=\"b.md\"><del>b</del></a></font>"));
  CHECK(Contains(html, muted + "<del>e</del></font>"));
  for (const std::string open : {"c", "d", "f"}) {
    CAPTURE(open);
    CHECK_FALSE(Contains(html, "<del>" + open));
  }
  // Without the colour of what is finished.
  const auto spans = Parse("~~a~~").at(0).spans;
  CHECK(spans.at(0).strike);
  CHECK_FALSE(spans.at(0).done);
}

TEST_CASE("the preview has the marks of the editor") {
  const auto html =
      Html("- a\n- [x] b\n- [ ] c\n\n4. d\n\n---\n\n### e\n\n##### f\n");
  CHECK(Contains(html, "<mark kind=\"bullet\">"));
  CHECK(Contains(html, "<mark kind=\"done\">"));
  CHECK(Contains(html, "<mark kind=\"task\">"));
  CHECK(Contains(html, "<mark kind=\"rule\">"));
  CHECK(Contains(html, "4."));
  // Headings from the third on have one size, as in the editor.
  CHECK(Contains(html, "<font size=\"4\" color=\"#000000\"><b>e"));
  CHECK(Contains(html, "<font size=\"4\" color=\"#000000\"><b>f"));
}

TEST_CASE("lines of a paragraph stay apart") {
  const auto blocks = Parse("one\ntwo\n");
  REQUIRE(blocks.at(0).spans.size() == 3);
  CHECK(blocks[0].spans[1].line_break);
  CHECK(Contains(Html("one\ntwo\n"), "one<br>two"));
}

TEST_CASE("blocks know where they are in the note") {
  const std::string source =
      "# Title\n\ntext\n\n- one\n- two\n\n```\ncode\n```\n";
  const auto blocks = Parse(source);
  CHECK(blocks.at(0).begin == source.find("Title"));
  CHECK(blocks.at(1).begin == source.find("text"));
  CHECK(blocks.at(2).begin == source.find("one"));
  CHECK(blocks.at(2).children.at(1).begin == source.find("two"));
  CHECK(blocks.at(3).begin == source.find("code"));
  // A rule has no text.
  CHECK_FALSE(Parse("---\n").at(0).begin.has_value());
  CHECK(Contains(Html(source), "<place at=\"9\">"));
}

TEST_CASE("deeply nested input stays bounded") {
  const auto blocks = Parse(std::string(100000, '>') + " deep\n");
  int depth = 0;
  for (const auto* list = &blocks; !list->empty();
       list = &list->front().children) {
    ++depth;
  }
  REQUIRE(depth <= mandua::markdown::kMaxDepth);
  REQUIRE(Contains(ToHtml(blocks, {}), "deep"));
}

TEST_CASE("Diagrams are told from other code") {
  const auto blocks = Parse(
      "```mermaid\nA --> B\n```\n\n"
      "- item\n\n  ~~~ Mermaid title\n  C --> D\n  ~~~\n\n"
      "```cpp\nint x;\n```\n\n    indented\n");
  CHECK(mandua::markdown::DiagramsIn(blocks) ==
        std::vector<std::string>{"A --> B", "C --> D"});

  mandua::markdown::HtmlStyle style;
  style.diagram = [](const std::string& source) {
    return source.starts_with("A") ? mandua::markdown::Figure{"<figure>", ""}
                                   : mandua::markdown::Figure{"", "No <good>"};
  };
  const auto html = ToHtml(blocks, style);
  CHECK(Contains(html, "<figure>"));
  CHECK_FALSE(Contains(html, "A&nbsp;"));
  // The source stays, with the reason below.
  CHECK(Contains(html, "No &lt;good&gt;"));
  CHECK(html.find("D") < html.find("No &lt;good"));
  CHECK(Contains(html, "int"));
}

TEST_CASE("Images need no description") {
  const auto blocks = mandua::markdown::Parse("![](a.png)");
  REQUIRE(blocks.size() == 1);
  REQUIRE(blocks[0].spans.size() == 1);
  CHECK(blocks[0].spans[0].image == "a.png");
  CHECK(mandua::markdown::ToHtml(blocks, {}).find("[image: a.png]") !=
        std::string::npos);
}

TEST_CASE("markdown: the date of a task is named in full") {
  const auto text = [](const std::string& source) {
    const auto blocks = mandua::markdown::Parse(source);
    const auto& item = blocks.at(0).children.at(0);
    const auto& spans =
        item.spans.empty() ? item.children.at(0).spans : item.spans;
    std::string all;
    for (const auto& span : spans) all += span.text;
    return all;
  };
  CHECK(text("- [ ] Pay **rent** due:2027-01-01 at:21:00 now") ==
        "Pay rent Fri 1 Jan 2027, 21:00 now");
  CHECK(text("- [x] Pay due:2027-01-01\n\n  more") == "Pay Fri 1 Jan 2027");
  // Elsewhere they are only words.
  CHECK(text("- [ ] Pay due:2027-01-01 every:2weeks") ==
        "Pay Fri 1 Jan 2027, every 2 weeks");
  CHECK(text("- Pay due:2027-01-01") == "Pay due:2027-01-01");
  CHECK(text("- [ ] Pay `due:2027-01-01`") == "Pay due:2027-01-01");
  CHECK(text("- [ ] Pay due:soon") == "Pay due:soon");
}

TEST_CASE("the link around a place is found, with or without brackets") {
  const auto at = [](const std::string& source, const std::string& place) {
    const auto link = mandua::markdown::LinkAt(source, source.find(place));
    return link ? (link->wiki ? "wiki " : "") + link->target : std::string();
  };
  const std::string line =
      "see [the **big** site](https://a.org/x_(y)?a=1&b=2 \"A\") or "
      "https://b.org/c, [[Plan|it]] and [b](b.md).\n";
  for (const char* place : {"[the", "the", "big", "site", "a.org", "b=2"}) {
    CAPTURE(place);
    CHECK(at(line, place) == "https://a.org/x_(y)?a=1&b=2");
  }
  CHECK(at(line, "b.org") == "https://b.org/c");
  CHECK(at(line, "Plan") == "wiki Plan");
  CHECK(at(line, "b.md") == "b.md");
  for (const char* place : {"see", " or", ", [[", " and", ".\n"}) {
    CAPTURE(place);
    CHECK(at(line, place).empty());
  }
  CHECK(at("<https://a.org>", "a.org") == "https://a.org");
  CHECK(at("[a][r]\n\n[r]: https://a.org\n", "r]") == "https://a.org");
  CHECK(at("| a |\n|---|\n| [b](https://c.org) |\n", "b]") == "https://c.org");
  // Code and images are not links.
  CHECK(at("`https://a.org`", "a.org").empty());
  CHECK(at("```\nhttps://a.org\n```\n", "a.org").empty());
  CHECK(at("![a](https://a.org/b.png)", "a.org").empty());
  CHECK(at("", "").empty());
}

TEST_CASE("only http and https are given to a browser") {
  using mandua::markdown::IsWebAddress;
  CHECK(IsWebAddress("https://a.org"));
  CHECK(IsWebAddress("HTTP://a.org/b?c#d"));
  for (const char* other :
       {"", "https://", "file:///etc/passwd", "javascript:alert(1)",
        "mailto:ana@example.org", "https.md", "-https://a.org",
        "https://a.org/b c", "https://a.org/\n"}) {
    CAPTURE(other);
    CHECK_FALSE(IsWebAddress(other));
  }
}
