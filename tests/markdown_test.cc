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
       {"", "#part", "https://example.org", "mailto:a@example.org", "/etc/passwd",
        "../../secret", "%2e%2e/%2e%2e/secret", ".mandua/sync.sqlite",
        "a/.hidden", "a\\b", "bad%00name"}) {
    REQUIRE_FALSE(LinkedPath("work/Plan", target));
  }
}

TEST_CASE("the preview avoids layouts the viewer draws badly") {
  // A paragraph tag would push the text below its list marker.
  REQUIRE(Contains(Html("- one\n\n- two\n"), "<li>one</li>"));
  REQUIRE_FALSE(Contains(Html("> quoted\n"), "<p>quoted"));
  REQUIRE(Contains(Html("```\na\n\tb c\n```\n"),
                   "a<br>&nbsp;&nbsp;&nbsp;&nbsp;b&nbsp;c"));
  REQUIRE(Contains(Html("~~gone~~\n"), "<del>gone</del>"));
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
