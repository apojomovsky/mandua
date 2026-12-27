#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>

#include <nlohmann/json.hpp>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/places.h"

namespace mandua::pdf {
namespace {

using Json = nlohmann::ordered_json;

constexpr std::array kSides = {"top", "right", "bottom", "left"};
constexpr const char* kPageNumbers = "{page} / {pages}";

std::filesystem::path FileOf(const std::filesystem::path& root) {
  return root / ".mandua" / "pdf.json";
}

std::string Short(double number) {
  return Json(number == std::floor(number) ? Json(static_cast<int>(number))
                                           : Json(number))
      .dump();
}

double Number(const std::string& key, const Json& value, double least,
              double most) {
  if (!value.is_number() || !(value.get<double>() >= least) ||
      !(value.get<double>() <= most)) {
    throw std::runtime_error(Tr("\"{0}\" has to be a number from {1} to {2}",
                                key, Short(least), Short(most)));
  }
  return value.get<double>();
}

bool Choice(const std::string& key, const Json& value) {
  if (!value.is_boolean()) {
    throw std::runtime_error(Tr("\"{0}\" has to be true or false", key));
  }
  return value.get<bool>();
}

std::string Text(const std::string& key, const Json& value) {
  if (!value.is_string()) {
    throw std::runtime_error(Tr("\"{0}\" has to be a text", key));
  }
  return value.get<std::string>();
}

std::string Colour(const std::string& key, const Json& value) {
  auto text = value.is_string() ? value.get<std::string>() : std::string("?");
  if (!text.empty() && (text.size() != 7 || text[0] != '#' ||
                        text.find_first_not_of("0123456789abcdefABCDEF", 1) !=
                            std::string::npos)) {
    throw std::runtime_error(
        Tr("\"{0}\" has to be a colour such as #7048d8", key));
  }
  return text;
}

std::string Paper(const std::string& key, const Json& value) {
  std::string names;
  for (const auto paper : kPapers) {
    if (value == paper) return std::string(paper);
    names += (names.empty() ? "" : ", ") + std::string(paper);
  }
  throw std::runtime_error(Tr("\"{0}\" has to be one of: {1}", key, names));
}

Margins Around(const std::string& key, const Json& value) {
  constexpr double least = 5;
  constexpr double most = 60;
  if (!value.is_object()) {
    const double all = Number(key, value, least, most);
    return {all, all, all, all};
  }
  Margins margins;
  const std::array sides = {&margins.top, &margins.right, &margins.bottom,
                            &margins.left};
  for (const auto& [name, size] : value.items()) {
    const std::string whole = key + "." + name;
    const auto* const side = std::find(kSides.begin(), kSides.end(), name);
    if (side == kSides.end()) {
      throw std::runtime_error(Tr("The format has no \"{0}\"", whole));
    }
    *sides.at(static_cast<std::size_t>(side - kSides.begin())) =
        Number(whole, size, least, most);
  }
  return margins;
}

Json Parsed(std::string_view text) {
  // Comments are welcome, as people write it.
  auto json = Json::parse(text, nullptr, false, true);
  if (!json.is_object()) {
    throw std::runtime_error(Tr("The format is not valid JSON"));
  }
  return json;
}

Format Read(const Json& json) {
  Format format;
  for (const auto& [key, value] : json.items()) {
    if (key == "paper") {
      format.paper = Paper(key, value);
    } else if (key == "landscape") {
      format.landscape = Choice(key, value);
    } else if (key == "margin") {
      format.margins = Around(key, value);
    } else if (key == "font") {
      format.font = Text(key, value);
    } else if (key == "code_font") {
      format.code_font = Text(key, value);
    } else if (key == "text_size") {
      format.text_size = Number(key, value, 7, 20);
    } else if (key == "line_height") {
      format.line_height = Number(key, value, 1, 2.5);
    } else if (key == "accent") {
      format.accent = Colour(key, value);
    } else if (key == "header") {
      format.header = Text(key, value);
    } else if (key == "footer") {
      format.footer = Text(key, value);
    } else if (key == "contents") {
      format.contents = Choice(key, value);
    } else {
      throw std::runtime_error(Tr("The format has no \"{0}\"", key));
    }
  }
  return format;
}

std::optional<std::string> Contents(const std::filesystem::path& file) {
  std::ifstream input(file, std::ios::binary);
  if (!input) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(input), {});
}

std::filesystem::path FileName(std::string_view id) {
  // With no slash this is the whole name.
  return PathFromUtf8(std::string(id.substr(id.find_last_of('/') + 1)) +
                      ".pdf");
}

Json Told(const Margins& margins) {
  if (margins == Margins{margins.top, margins.top, margins.top, margins.top}) {
    return margins.top;
  }
  return {{"top", margins.top},
          {"right", margins.right},
          {"bottom", margins.bottom},
          {"left", margins.left}};
}

}  // namespace

Format ReadFormat(std::string_view json) {
  return Read(Parsed(json));
}

Format LoadFormat(const std::filesystem::path& root) {
  const auto text = Contents(FileOf(root));
  if (!text) return {};
  try {
    return ReadFormat(*text);
  } catch (const std::runtime_error& error) {
    throw std::runtime_error(ShortPath(HostPath(root, ".mandua/pdf.json")) +
                             ": " + error.what());
  }
}

const ProfileName& NameOf(Profile profile) {
  for (const auto& name : kProfiles) {
    if (name.profile == profile) return name;
  }
  return kProfiles[0];
}

Profile ProfileOf(std::string_view key) {
  std::string names;
  for (const auto& name : kProfiles) {
    if (key == name.key) return name.profile;
    names += (names.empty() ? "" : ", ") + std::string(name.key);
  }
  throw std::runtime_error(
      Tr("\"{0}\" has to be one of: {1}", std::string(key), names));
}

Profile LastProfile(const std::filesystem::path& root) {
  const auto last = ExportProfile();
  for (const auto& name : kProfiles) {
    if (last == name.key) return name.profile;
  }
  std::error_code ignored;
  return std::filesystem::exists(FileOf(root), ignored) ? Profile::kCustom
                                                        : Profile::kPage;
}

Format FormatOf(Profile profile, const std::filesystem::path& root) {
  if (profile == Profile::kCustom) return LoadFormat(root);
  Format format;
  if (profile == Profile::kPhone) {
    // Readers fit the width of the page to the screen, which is about that.
    format.paper = "phone";
    format.margins = {6, 5, 6, 5};
    format.text_size = 8;
    format.footer = "";
  }
  return format;
}

void SaveFormat(const std::filesystem::path& root, const Format& format) {
  const auto text = Contents(FileOf(root));
  Json json = text ? Parsed(*text) : Json::object();
  const Format before = Read(json);
  if (format.paper != before.paper) json["paper"] = format.paper;
  if (!(format.margins == before.margins)) {
    json["margin"] = Told(format.margins);
  }
  if (format.text_size != before.text_size) {
    json["text_size"] = format.text_size;
  }
  if (format.contents != before.contents) json["contents"] = format.contents;
  if (format.footer != before.footer) {
    if (format.footer) {
      json["footer"] = *format.footer;
    } else {
      json.erase("footer");
    }
  }
  WriteFileAtomically(FileOf(root), json.dump(2) + "\n");
}

std::string UsualFormat() {
  const Format usual;
  return Json{{"paper", usual.paper},
              {"landscape", usual.landscape},
              {"margin", Told(usual.margins)},
              {"font", "Inter"},
              {"code_font", "JetBrains Mono"},
              {"text_size", usual.text_size},
              {"line_height", usual.line_height},
              {"accent", ""},
              {"header", ""},
              {"footer", kPageNumbers},
              {"contents", usual.contents}}
             .dump(2) +
         "\n";
}

std::filesystem::path UsualPath(std::string_view id) {
  return ExportFolder() / FileName(id);
}

std::filesystem::path PathOf(std::string_view typed, std::string_view id) {
  auto path = PathFromUtf8(typed);
  if (typed == "~" || typed.starts_with("~/")) {
    path = CurrentPlaces().home / PathFromUtf8(typed.substr(1)).relative_path();
  }
  path = std::filesystem::absolute(path).lexically_normal();
  std::error_code ignored;
  if (!path.has_filename() || std::filesystem::is_directory(path, ignored)) {
    return path / FileName(id);
  }
  if (!path.has_extension()) path += ".pdf";
  return path;
}

void Save(const std::filesystem::path& file, const Document& document) {
  std::error_code ignored;
  if (!std::filesystem::is_directory(file.parent_path(), ignored)) {
    throw std::runtime_error(
        Tr("There is no folder {0}", ShortPath(file.parent_path())));
  }
  try {
    WriteFileAtomically(file, document.bytes);
  } catch (const std::exception&) {
    throw std::runtime_error(Tr("Cannot write {0}", ShortPath(file)));
  }
}

std::vector<std::filesystem::path> FontsOf(
    const std::filesystem::path& program) {
  std::vector<std::filesystem::path> fonts;
  std::error_code ignored;
  for (const auto& entry :
       std::filesystem::directory_iterator(program / "fonts", ignored)) {
    const auto extension = entry.path().extension();
    if (extension == ".otf" || extension == ".ttf") {
      fonts.push_back(entry.path());
    }
  }
  std::sort(fonts.begin(), fonts.end());
  return fonts;
}

}  // namespace mandua::pdf
