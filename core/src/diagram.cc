#include "mandua/diagram.h"

#include <merman.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iterator>
#include <list>
#include <mutex>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/language.h"
#include "mandua/text.h"

namespace mandua {
namespace {

using Json = nlohmann::json;

// As Mermaid does.
constexpr std::size_t kLongestSource = 50000;
// Drawing holds up the app, so it gives up early.
constexpr std::uint64_t kMostMilliseconds = 1500;
// Android has Roboto, and no font that is the usual one without a name.
constexpr const char* kFontFamily = "Inter, Roboto, sans-serif";
// The first picture also reads the fonts, which has taken 26 seconds on a slow
// disk. Giving up saves nothing: the next diagrams would have to read them, and
// would run out of their own time.
constexpr std::uint64_t kMostMillisecondsToLoad = 120000;
// Tells drawings for paper from pictures, which have a scale.
constexpr double kForPaper = -1;
constexpr std::size_t kRemembered = 64;
// Longer explanations do not help.
constexpr std::size_t kLongestReason = 200;
// Colours of slices, branches and the like, each clear of its neighbours.
constexpr std::array kDarkPalette = {"#5f4ba3", "#2c6a87", "#3a7350",
                                     "#80602b", "#8a465b", "#46599a",
                                     "#2c716f", "#7f5036"};
constexpr std::array kLightPalette = {"#cdc3f5", "#b9ddee", "#c0e5cb",
                                      "#f3dda9", "#f4c4cf", "#c4d1f6",
                                      "#b8e5e0", "#f2cfb7"};
// Where a PNG file has its width.
constexpr std::size_t kPngWidth = 16;

MermanNativeSlice Slice(std::string_view bytes) {
  return {MERMAN_NATIVE_STRUCT_SIZE(MermanNativeSlice),
          bytes.empty() ? nullptr
                        : reinterpret_cast<const std::uint8_t*>(bytes.data()),
          bytes.size()};
}

const MermanNativeApi& Api() {
  static const MermanNativeApi api = [] {
    MermanNativeApiRequest request{};
    request.struct_size = MERMAN_NATIVE_STRUCT_SIZE(MermanNativeApiRequest);
    request.expected_abi_version = MERMAN_NATIVE_ABI_VERSION;
    request.expected_minimum_prefix_layout_digest =
        Slice(MERMAN_NATIVE_ABI_MINIMUM_PREFIX_LAYOUT_DIGEST);
    MermanNativeApi found{};
    found.struct_size = MERMAN_NATIVE_STRUCT_SIZE(MermanNativeApi);
    if (merman_get_native_api(&request, &found) != MERMAN_NATIVE_STATUS_OK) {
      throw std::runtime_error(Tr("Diagrams are not available"));
    }
    return found;
  }();
  return api;
}

// What a call gave, which has to be given back.
class Result {
 public:
  Result() = default;
  ~Result() { Api().result_free(&raw_); }
  Result(const Result&) = delete;
  Result& operator=(const Result&) = delete;

  MermanNativeResult* Raw() { return &raw_; }
  std::string Data() const { return Copy(raw_.data); }
  Json Details() const {
    return Json::parse(Copy(raw_.metadata_or_error_json), nullptr, false);
  }

 private:
  static std::string Copy(const MermanNativeBuffer& buffer) {
    if (buffer.data == nullptr) return {};
    return {reinterpret_cast<const char*>(buffer.data), buffer.len};
  }

  MermanNativeResult raw_ = MERMAN_NATIVE_RESULT_INIT;
};

// Limits how long a call may take.
class Deadline {
 public:
  explicit Deadline(std::uint64_t milliseconds) {
    Result result;
    if (Api().operation_control_new(milliseconds, 1, &token_, result.Raw()) !=
        MERMAN_NATIVE_STATUS_OK) {
      throw std::runtime_error(Tr("Diagrams are not available"));
    }
  }
  ~Deadline() { Api().operation_control_release(token_); }
  Deadline(const Deadline&) = delete;
  Deadline& operator=(const Deadline&) = delete;

  MermanNativeOperationControlToken Token() const { return token_; }

 private:
  MermanNativeOperationControlToken token_ = 0;
};

// Some diagrams mark the current day.
std::string Today() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char text[16];
  return {text, std::strftime(text, sizeof(text), "%Y-%m-%d", &local)};
}

// Says what is wrong in terms of the lines of the note.
std::string Explain(MermanNativeStatus status, const Json& details,
                    const std::string& source) {
  if (status == MERMAN_NATIVE_STATUS_CANCELLED ||
      status == MERMAN_NATIVE_STATUS_RESOURCE_LIMIT_EXCEEDED) {
    return Tr("This diagram is too large to draw");
  }
  const Json diagnostic =
      details.is_object()
          ? details.value("/details/diagnostic"_json_pointer, Json::object())
          : Json::object();
  if (status == MERMAN_NATIVE_STATUS_NO_DIAGRAM ||
      diagnostic.value("code", Json()) == "merman.parse.no_diagram_detected") {
    return Tr("This is not a kind of diagram that Mermaid has");
  }
  if (status != MERMAN_NATIVE_STATUS_PARSE_ERROR) {
    return Tr("This diagram cannot be drawn");
  }
  std::string text = Tr("Not a valid diagram");
  const auto start = diagnostic.value("/span/start"_json_pointer, Json());
  if (start.is_number_unsigned()) {
    const auto at = std::min(start.get<std::size_t>(), source.size());
    const auto line =
        std::count(source.begin(),
                   source.begin() + static_cast<std::ptrdiff_t>(at), '\n') +
        1;
    text = Tr("Not a valid diagram, line {0}", line);
  }
  // What the engine says, without the kind of diagram and the first line only.
  const Json message =
      details.is_object() ? details.value("message", Json()) : Json();
  std::string reason = message.is_string() ? message.get<std::string>() : "";
  const auto kind = reason.find("): ");
  if (kind == std::string::npos) return text;
  reason = reason.substr(kind + 3);
  reason.resize(std::min(reason.find('\n'), reason.size()));
  return reason.empty() || reason.size() > kLongestReason ||
                 !IsValidUtf8(reason)
             ? text
             : text + ": " + reason;
}

std::string ReadBytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

// Reads the width from the header of a PNG file.
int PngWidth(const std::string& png) {
  if (png.size() < kPngWidth + 4) return 0;
  int width = 0;
  for (std::size_t i = kPngWidth; i < kPngWidth + 4; ++i) {
    width = width << 8 | static_cast<unsigned char>(png[i]);
  }
  return width;
}

// In its settings, which come before anything else.
bool ChoosesTheme(const std::string& source) {
  const std::size_t start = source.find_first_not_of(" \t\r\n");
  if (start == std::string::npos) return false;
  const bool front = source.compare(start, 3, "---") == 0;
  if (!front && source.compare(start, 3, "%%{") != 0) return false;
  const std::size_t end = source.find(front ? "\n---" : "}%%", start + 3);
  return source.substr(start, end - start).find("theme") != std::string::npos;
}

// Names of Mermaid for the parts that most kinds have.
Json Variables(const DiagramColours& colours, bool dark) {
  Json variables = {{"fontFamily", kFontFamily}};
  for (const char* name :
       {"primaryColor", "mainBkg", "actorBkg", "labelBoxBkgColor", "stateBkg",
        "activationBkgColor", "personBkg", "requirementBackground"}) {
    variables[name] = colours.fill;
  }
  for (const char* name :
       {"primaryBorderColor", "nodeBorder", "actorBorder",
        "labelBoxBorderColor", "stateBorder", "activationBorderColor",
        "personBorder", "requirementBorderColor", "clusterBorder"}) {
    variables[name] = colours.outline;
  }
  for (const char* name :
       {"lineColor", "defaultLinkColor", "signalColor", "actorLineColor",
        "transitionColor", "arrowheadColor", "relationColor"}) {
    variables[name] = colours.line;
  }
  for (const char* name :
       {"textColor", "primaryTextColor", "nodeTextColor", "titleColor",
        "actorTextColor", "signalTextColor", "labelTextColor", "loopTextColor",
        "classText", "stateLabelColor", "transitionLabelColor",
        "requirementTextColor", "relationLabelColor"}) {
    variables[name] = colours.text;
  }
  for (const char* name : {"background", "edgeLabelBackground", "clusterBkg",
                           "relationLabelBackground", "labelBackgroundColor"}) {
    variables[name] = colours.surface;
  }
  // Kinds that tell things apart by colour, with text over most of them.
  const auto& palette = dark ? kDarkPalette : kLightPalette;
  std::string bars = colours.outline;
  for (int i = 0; i < 12; ++i) {
    const char* colour =
        palette.at(static_cast<std::size_t>(i) % palette.size());
    const auto number = std::to_string(i);
    variables["cScale" + number] = colour;
    variables["cScaleLabel" + number] = colours.text;
    variables["cScaleInv" + number] = colours.line;
    variables["pie" + std::to_string(i + 1)] = colour;
    if (i < 8) {
      variables["git" + number] = colour;
      variables["gitBranchLabel" + number] = colours.text;
    }
    bars += std::string(",") + colour;
  }
  for (const char* name : {"pieTitleTextColor", "pieSectionTextColor",
                           "pieLegendTextColor", "commitLabelColor"}) {
    variables[name] = colours.text;
  }
  for (const char* name :
       {"pieStrokeColor", "pieOuterStrokeColor", "commitLabelBackground"}) {
    variables[name] = colours.surface;
  }
  variables["pieOpacity"] = "1";
  variables["xyChart"] = {{"plotColorPalette", bars}};
  return variables;
}

// The same diagram from top to bottom, if it goes from side to side.
std::optional<std::string> Upright(const std::string& source) {
  static const std::regex sideways(
      R"(^([ \t]*(?:flowchart|graph|flowchart-elk|direction)[ \t]+)(?:LR|RL)\b)",
      std::regex::multiline | std::regex::optimize);
  if (!std::regex_search(source, sideways)) return std::nullopt;
  return std::regex_replace(source, sideways, "$1TB");
}

}  // namespace

class Diagrams::Engine {
 public:
  // With no fonts, those of the system are used.
  explicit Engine(const std::vector<std::filesystem::path>& fonts) {
    const std::string options = Json{
        {"version", 4},
        {"compatibility", "mermaid-12"},
        {"background", "transparent"},
        {"site_config",
         {{"look", "classic"},
          {"fontFamily", kFontFamily},
          {"themeVariables", {{"fontFamily", kFontFamily}}}}},
        {"resources",
         {{"limits",
           {{"max_raster_width", 8192},
            {"max_raster_height", 8192},
            {"max_raster_pixels",
             32 << 20}}}}}}.dump();
    Result result;
    MermanNativeStatus status = MERMAN_NATIVE_STATUS_OK;
    if (fonts.empty()) {
      MermanNativeEngineConfig config{};
      config.struct_size = MERMAN_NATIVE_STRUCT_SIZE(MermanNativeEngineConfig);
      config.options_json = Slice(options);
      status = Api().engine_new(&config, &token_, result.Raw());
    } else {
      std::vector<std::string> files;
      files.reserve(fonts.size());
      std::vector<MermanNativeSlice> slices;
      for (const auto& font : fonts) {
        files.push_back(ReadBytes(font));
        slices.push_back(Slice(files.back()));
      }
      MermanNativeFontEngineConfig config{};
      config.struct_size =
          MERMAN_NATIVE_STRUCT_SIZE(MermanNativeFontEngineConfig);
      config.options_json = Slice(options);
      config.fonts = slices.data();
      config.font_count = slices.size();
      status = Api().engine_new_with_fonts(&config, &token_, result.Raw());
    }
    if (status != MERMAN_NATIVE_STATUS_OK) {
      throw std::runtime_error(Tr("Diagrams are not available"));
    }
  }
  ~Engine() { Api().engine_try_close(token_); }
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  // Reads the fonts, once. It is apart so that the limit is only about a
  // diagram: one that was given up is not drawn again until it changes.
  void Load() {
    if (std::exchange(loaded_, true)) return;
    MermanNativeStatus status = MERMAN_NATIVE_STATUS_OK;
    Draw(MERMAN_NATIVE_OPERATION_PNG, "flowchart LR\n  A", Json::object(),
         status, kMostMillisecondsToLoad);
  }

  // Draws and tells how it went.
  Drawing Draw(MermanNativeOperationCode operation, const std::string& source,
               const Json& options, MermanNativeStatus& status,
               std::uint64_t milliseconds = kMostMilliseconds) const {
    const auto text = options.dump();
    MermanNativeOperationRequest request{};
    request.struct_size =
        MERMAN_NATIVE_STRUCT_SIZE(MermanNativeOperationRequest);
    request.operation = operation;
    request.source = Slice(source);
    request.uri = Slice({});
    request.options_json = Slice(text);
    const Deadline deadline(milliseconds);
    Result result;
    status = Api().execute_collect_controlled(token_, deadline.Token(),
                                              &request, result.Raw());
    const auto details = result.Details();
    Drawing drawing;
    if (status != MERMAN_NATIVE_STATUS_OK) {
      drawing.problem = Explain(status, details, source);
      return drawing;
    }
    drawing.content = result.Data();
    if (details.is_object()) {
      drawing.columns =
          details.value("/output_plan/emitted_width"_json_pointer, 0);
    }
    return drawing;
  }

 private:
  MermanNativeEngineToken token_ = 0;
  bool loaded_ = false;
};

// The last drawings, the most recent first.
struct Diagrams::Memory {
  std::shared_ptr<const Drawing> Find(const Key& key) {
    const auto found =
        std::find_if(drawings.begin(), drawings.end(), [&key](const auto& one) {
          return one.first == key;
        });
    if (found == drawings.end()) return nullptr;
    drawings.splice(drawings.begin(), drawings, found);
    return found->second;
  }

  std::shared_ptr<const Drawing> Keep(const Key& key, Drawing drawing) {
    drawings.emplace_front(key, std::make_shared<Drawing>(std::move(drawing)));
    if (drawings.size() > kRemembered) drawings.pop_back();
    return drawings.front().second;
  }

  std::list<std::pair<Key, std::shared_ptr<const Drawing>>> drawings;
};

Diagrams::Diagrams(std::vector<std::filesystem::path> fonts)
    : fonts_(std::move(fonts)), memory_(std::make_unique<Memory>()) {}

Diagrams::~Diagrams() = default;

void Diagrams::Prepare() {
  try {
    {
      const std::lock_guard guard(mutex_);
      if (!engine_) engine_ = std::make_unique<Engine>(fonts_);
      engine_->Load();
    }
    // Apart, as it is slow and most diagrams do not need them.
    if (!fonts_.empty()) SystemFonts();
  } catch (const std::runtime_error&) {
    // Drawing will say so, as it does without preparing.
  }
}

const Diagrams::Engine& Diagrams::SystemFonts() {
  const std::lock_guard guard(system_mutex_);
  if (!system_) {
    auto system =
        std::make_unique<Engine>(std::vector<std::filesystem::path>());
    system->Load();
    system_ = std::move(system);
  }
  return *system_;
}

std::shared_ptr<const Drawing> Diagrams::Picture(const std::string& source,
                                                 const PictureLook& look) {
  return Remember(
      {source, Today(), look.dark, look.scale, look.width, look.colours}, [&] {
        return DrawPicture(source, look);
      });
}

std::shared_ptr<const Drawing> Diagrams::Vector(const std::string& source,
                                                const DiagramColours& colours) {
  return Remember({source, Today(), false, kForPaper, 0, colours}, [&] {
    return DrawVector(source, colours);
  });
}

std::shared_ptr<const Drawing> Diagrams::Text(const std::string& source,
                                              int columns) {
  return Remember({source, Today(), false, 0, columns, std::nullopt}, [&] {
    return DrawText(source, columns);
  });
}

template <typename Draw>
std::shared_ptr<const Drawing> Diagrams::Remember(const Key& key, Draw draw) {
  const std::lock_guard guard(mutex_);
  if (auto known = memory_->Find(key)) return known;
  if (std::get<0>(key).size() > kLongestSource) {
    return memory_->Keep(key, {{}, 0, Tr("This diagram is too large to draw")});
  }
  Drawing drawing;
  try {
    if (!engine_) engine_ = std::make_unique<Engine>(fonts_);
    drawing = draw();
  } catch (const std::runtime_error& error) {
    // Notes can be read all the same.
    drawing = {{}, 0, error.what()};
  }
  return memory_->Keep(key, std::move(drawing));
}

template <typename Draw, typename Status>
Drawing Diagrams::WithFonts(Draw draw, const Status& status,
                            const Engine*& engine) {
  engine_->Load();
  engine = engine_.get();
  auto drawing = draw(*engine);
  if (status == MERMAN_NATIVE_STATUS_RENDER_ERROR && !fonts_.empty()) {
    // Perhaps other letters, or emoji.
    engine = &SystemFonts();
    drawing = draw(*engine);
  }
  return drawing;
}

Drawing Diagrams::DrawVector(const std::string& source,
                             const DiagramColours& colours) {
  // Without what only browsers understand.
  Json options = {{"fixed_today", Today()},
                  {"site_config", {{"theme", "default"}}},
                  {"svg", {{"pipeline", "resvg-safe"}}}};
  if (!ChoosesTheme(source)) {
    options["site_config"]["themeVariables"] = Variables(colours, false);
  }
  MermanNativeStatus status = MERMAN_NATIVE_STATUS_OK;
  const Engine* engine = nullptr;
  return WithFonts(
      [&](const Engine& chosen) {
        return chosen.Draw(MERMAN_NATIVE_OPERATION_SVG, source, options,
                           status);
      },
      status, engine);
}

Drawing Diagrams::DrawPicture(const std::string& source,
                              const PictureLook& look) {
  Json options = {
      {"fixed_today", Today()},
      {"site_config", {{"theme", look.dark ? "dark" : "default"}}},
      {"raster", {{"scale", look.scale}, {"matte", "transparent"}}}};
  if (look.colours && !ChoosesTheme(source)) {
    options["site_config"]["themeVariables"] =
        Variables(*look.colours, look.dark);
  }
  MermanNativeStatus status = MERMAN_NATIVE_STATUS_OK;
  const auto draw = [&](const Engine& engine) {
    return engine.Draw(MERMAN_NATIVE_OPERATION_PNG, source, options, status);
  };
  const Engine* engine = nullptr;
  auto drawing = WithFonts(draw, status, engine);
  const bool wide =
      status == MERMAN_NATIVE_STATUS_OK
          ? PngWidth(drawing.content) > look.width
          : status == MERMAN_NATIVE_STATUS_RESOURCE_LIMIT_EXCEEDED;
  if (look.width > 0 && wide) {
    // Only now, as fitting would also enlarge the narrow ones.
    options["raster"]["scale"] = 1;
    options["raster"]["fit_to"] = {{"width", look.width}};
    drawing = draw(*engine);
  }
  return drawing;
}

Drawing Diagrams::DrawText(const std::string& source, int columns) {
  Json options = {{"fixed_today", Today()}};
  if (columns > 0) {
    options["ascii"] = {{"max_width", columns}, {"layout_profile", "auto"}};
  }
  MermanNativeStatus status = MERMAN_NATIVE_STATUS_OK;
  const auto draw = [&](const std::string& text) {
    return engine_->Draw(MERMAN_NATIVE_OPERATION_ASCII, text, options, status);
  };
  auto drawing = draw(source);
  if (status == MERMAN_NATIVE_STATUS_INVALID_ARGUMENT && columns > 0) {
    // Most kinds have a single layout.
    options["ascii"].erase("layout_profile");
    drawing = draw(source);
  }
  if (drawing.problem.empty() && columns > 0 && drawing.columns > columns) {
    if (const auto upright = Upright(source)) {
      auto other = draw(*upright);
      if (other.problem.empty() && other.columns < drawing.columns) {
        drawing = std::move(other);
      }
    }
  }
  return drawing;
}

}  // namespace mandua
