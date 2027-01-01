#include "mandua/sketch.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/language.h"

#include "english_in.h"

namespace mandua {
namespace {

using Kind = SketchShape::Kind;

struct Area {
  double left;
  double top;
  double right;
  double bottom;
};

// All that a shape may cover, with the thickness of its lines.
Area AreaOf(const SketchShape& shape) {
  const double edge = shape.kind == Kind::kDot ? 0 : kSketchStroke / 2.0;
  switch (shape.kind) {
    case Kind::kBox:
    case Kind::kLine:
      return {std::min(shape.x, shape.x + shape.width) - edge,
              std::min(shape.y, shape.y + shape.height) - edge,
              std::max(shape.x, shape.x + shape.width) + edge,
              std::max(shape.y, shape.y + shape.height) + edge};
    case Kind::kArc:
    case Kind::kDot:
      return {shape.x - shape.radius - edge, shape.y - shape.radius - edge,
              shape.x + shape.radius + edge, shape.y + shape.radius + edge};
    case Kind::kText: {
      // Bold digits are about 0.66 of their size.
      const double wide =
          shape.radius * 0.66 * static_cast<double>(shape.text.size()) / 2;
      return {shape.x - wide, shape.y - shape.radius / 2, shape.x + wide,
              shape.y + shape.radius / 2};
    }
  }
  return {-1, -1, -1, -1};
}

bool IsKnown(Ink ink) {
  return ink >= Ink::kMuted && ink <= Ink::kGround;
}

TEST_CASE("Every drawing has shapes that fit in it", "[sketch]") {
  for (const auto sketch : kSketches) {
    INFO(NameOf(sketch));
    const auto shapes = ShapesOf(sketch);
    CHECK(shapes.size() >= 5);
    for (const auto& shape : shapes) {
      const auto area = AreaOf(shape);
      INFO("At " << shape.x << ", " << shape.y);
      CHECK(area.left >= 0);
      CHECK(area.top >= 0);
      CHECK(area.right <= kSketchWidth);
      CHECK(area.bottom <= kSketchHeight);
      CHECK(IsKnown(shape.ink));
      CHECK((!shape.fill || IsKnown(*shape.fill)));
      // What would paint nothing.
      CHECK(
          (shape.kind != Kind::kBox || (shape.width > 0 && shape.height > 0)));
      CHECK(
          (shape.kind != Kind::kLine || shape.width != 0 || shape.height != 0));
      CHECK(
          (shape.kind != Kind::kArc || (shape.radius > 0 && shape.sweep > 0)));
      CHECK((shape.kind != Kind::kDot || shape.radius > 0));
      CHECK((shape.kind == Kind::kText) == !shape.text.empty());
    }
  }
}

TEST_CASE("Every drawing is listed once, and differs from the others",
          "[sketch]") {
  std::set<Sketch> all;
  std::set<std::string_view> names;
  std::set<std::string_view> descriptions;
  for (const auto sketch : kSketches) {
    // Names and descriptions are found by this.
    CHECK(static_cast<std::size_t>(sketch) == all.size());
    all.insert(sketch);
    names.insert(NameOf(sketch));
    descriptions.insert(DescriptionOf(sketch));
  }
  CHECK(all.size() == std::size(kSketches));
  CHECK(names.size() == all.size());
  CHECK(descriptions.size() == all.size());
  CHECK_FALSE(names.contains(""));
  CHECK_FALSE(descriptions.contains(""));
}

TEST_CASE("Drawings are described in Spanish too", "[sketch]") {
  const Speaking spanish("es");
  for (const auto sketch : kSketches) {
    const auto description = DescriptionOf(sketch);
    INFO(description);
    CHECK(Tr(description) != description);
  }
}

TEST_CASE("Colours tell who acts, what works and what does not", "[sketch]") {
  const auto has = [](Sketch sketch, Ink ink) {
    return std::ranges::any_of(ShapesOf(sketch), [&](const auto& shape) {
      return shape.ink == ink;
    });
  };
  for (const auto sketch : kSketches) {
    INFO(NameOf(sketch));
    const bool joined = sketch == Sketch::kComputerJoined ||
                        sketch == Sketch::kPhoneJoined ||
                        sketch == Sketch::kComputersJoined;
    const bool apart =
        sketch == Sketch::kComputerApart || sketch == Sketch::kPhoneApart;
    CHECK(has(sketch, Ink::kAccent) == !joined);
    CHECK(has(sketch, Ink::kGood) == (joined || sketch == Sketch::kAlwaysOn));
    CHECK(has(sketch, Ink::kWarning) == apart);
  }
}

TEST_CASE("The arrow of beginning again ends on its circle", "[sketch]") {
  const auto shapes = ShapesOf(Sketch::kBeginAgain);
  const auto arc = std::ranges::find(shapes, Kind::kArc, &SketchShape::kind);
  REQUIRE(arc != shapes.end());
  const double angle = arc->start * std::numbers::pi / 180;
  CHECK(std::abs(arc->x + arc->radius * std::cos(angle) - 214) < 0.5);
  CHECK(std::abs(arc->y + arc->radius * std::sin(angle) - 40) < 0.5);
}

}  // namespace
}  // namespace mandua
