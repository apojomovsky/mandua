#include "mandua/live_view.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

namespace {

using mandua::markdown::Glyph;
using mandua::markdown::LiveView;
using mandua::markdown::Look;
using mandua::markdown::ViewLive;

// One letter per byte: the look, `.` for hidden and `-` for visible symbols.
std::string Looks(const std::string& source) {
  constexpr char names[] = "t123mcbT-.";
  std::string out;
  const LiveView view = ViewLive(source);
  for (std::size_t i = 0; i < source.size(); ++i) {
    out +=
        source[i] == '\n' ? '\n' : names[static_cast<int>(view.bytes[i].look)];
  }
  return out;
}

}  // namespace

TEST_CASE("Symbols around text are hidden") {
  CHECK(Looks("# ab") == "..11");
  CHECK(Looks("## ab ##") == "...22...");
  CHECK(Looks("#### a") == ".....3");
  CHECK(Looks("a **b** *c*") == "tt..t..t.t.");
  CHECK(Looks("`a` ~~b~~") == ".c.t..m..");
  CHECK(Looks("[a](b) <http://c>") == ".t....t.tttttttt.");
  CHECK(Looks("[[a]] [[b|c]]") == "..t..t....t..");
  CHECK(Looks("a\\*") == "t.t");
}

TEST_CASE("Styles are recorded for each byte") {
  const auto view = ViewLive("***a*** ~~b~~ [c](d)");
  CHECK((view.bytes[3].bold && view.bytes[3].italic));
  CHECK(view.bytes[10].strike);
  CHECK(view.bytes[15].link);
  CHECK_FALSE(view.bytes[7].bold);
}

TEST_CASE("What cannot be drawn stays as source") {
  CHECK(Looks("![a](b)") == "--t----");
  CHECK(Looks("x ![](b) y") == "tt------tt");
  CHECK(Looks("x [](b)") == "tt-----");
  CHECK(Looks("[a]: b") == "------");
  CHECK(Looks("| a |\n| - |\n| b |") == "TTTTT\nTTTTT\nTTTTT");
  CHECK(Looks("| a |\r\n| - |\r\n| b |") == "TTTTTT\nTTTTTT\nTTTTT");
}

TEST_CASE("Code blocks include their fences and blank lines") {
  CHECK(Looks("```sh\na\n\n*b*\n```\nc") == "bbbbb\nb\n\nbbb\nbbb\nt");
  const auto view = ViewLive("```\na\n\nb\n```\n");
  for (const auto& byte : view.bytes) CHECK(byte.look == Look::kCodeBlock);
}

TEST_CASE("List markers, boxes, quotes and rules are drawn") {
  const auto view = ViewLive("- a\n- [x] b\n1. [ ] c\n> d\n\n---\n");
  REQUIRE(view.glyphs.size() == 5);
  CHECK(view.glyphs[0].kind == Glyph::Kind::kBullet);
  CHECK(view.glyphs[0].begin == 0);
  CHECK(view.glyphs[0].end == 1);
  CHECK(view.glyphs[1].kind == Glyph::Kind::kTask);
  CHECK(view.glyphs[1].lead == 4);
  CHECK(view.glyphs[1].begin == 6);
  CHECK(view.glyphs[1].end == 9);
  CHECK(view.glyphs[1].done);
  CHECK(view.glyphs[2].kind == Glyph::Kind::kTask);
  CHECK(view.glyphs[2].lead == view.glyphs[2].begin);
  CHECK_FALSE(view.glyphs[2].done);
  CHECK(view.glyphs[3].kind == Glyph::Kind::kQuote);
  CHECK(view.glyphs[4].kind == Glyph::Kind::kRule);
  CHECK(view.glyphs[4].end - view.glyphs[4].begin == 3);
}

TEST_CASE("Only list marks are drawn as such") {
  CHECK(ViewLive("*a* - b").glyphs.empty());
  CHECK(ViewLive("```\n- a\n```").glyphs.empty());
  const auto link = ViewLive("- [a](b)");
  REQUIRE(link.glyphs.size() == 1);
  CHECK(link.glyphs[0].kind == Glyph::Kind::kBullet);
}

TEST_CASE("A dash under text starts an item, not a heading") {
  CHECK(Looks("ab\n- ") == "tt\n--");
  CHECK(Looks("ab\ncd\r\n- ") == "tt\ntt-\n--");
  CHECK(ViewLive("ab\n- ").glyphs.size() == 1);
  CHECK(Looks("ab\n---") == "22\n---");
  CHECK(ViewLive("ab\n---").glyphs.empty());
}

TEST_CASE("Any prefix of a note can be shown") {
  const std::string text =
      "# a\r\n> - [x] **b** `c`\n1. *d* [e](f)\n\n```\ng\n```\n***\n|a|\n|-|"
      "\n|b|\n&amp; \xC3\xB1 \xFF [x]: y\n- ";
  for (std::size_t size = 0; size <= text.size(); ++size) {
    const auto view = ViewLive(text.substr(0, size));
    REQUIRE(view.bytes.size() == size);
    for (const auto& glyph : view.glyphs) {
      REQUIRE(glyph.lead <= glyph.begin);
      REQUIRE(glyph.begin < glyph.end);
      REQUIRE(glyph.end <= size);
    }
  }
}
