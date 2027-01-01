#include "android/bridge/sketches.h"

#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/sketch.h"

namespace mandua::android {
namespace {

// As Sketch.kt calls them.
const char* NameOf(Ink ink) {
  switch (ink) {
    case Ink::kMuted:
      return "muted";
    case Ink::kAccent:
      return "accent";
    case Ink::kGood:
      return "good";
    case Ink::kWarning:
      return "warning";
    case Ink::kText:
      return "text";
    case Ink::kInside:
      return "inside";
    case Ink::kGround:
      break;
  }
  return "ground";
}

const char* NameOf(SketchShape::Kind kind) {
  switch (kind) {
    case SketchShape::Kind::kBox:
      return "box";
    case SketchShape::Kind::kLine:
      return "line";
    case SketchShape::Kind::kArc:
      return "arc";
    case SketchShape::Kind::kDot:
      return "dot";
    case SketchShape::Kind::kText:
      break;
  }
  return "text";
}

nlohmann::json ToJson(const SketchShape& shape) {
  nlohmann::json all = {{"kind", NameOf(shape.kind)},
                        {"ink", NameOf(shape.ink)},
                        {"x", shape.x},
                        {"y", shape.y},
                        {"width", shape.width},
                        {"height", shape.height},
                        {"radius", shape.radius},
                        {"start", shape.start},
                        {"sweep", shape.sweep},
                        {"text", shape.text}};
  if (shape.fill) all["fill"] = NameOf(*shape.fill);
  return all;
}

}  // namespace

std::string Sketches() {
  auto all = nlohmann::json::object();
  for (const auto sketch : kSketches) {
    auto shapes = nlohmann::json::array();
    for (const auto& shape : ShapesOf(sketch)) shapes.push_back(ToJson(shape));
    all[std::string(mandua::NameOf(sketch))] = {
        {"description", DescriptionOf(sketch)}, {"shapes", std::move(shapes)}};
  }
  return all.dump();
}

}  // namespace mandua::android
