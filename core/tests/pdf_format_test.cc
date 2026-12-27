#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/places.h"

#include "test_directory.h"

namespace {

namespace fs = std::filesystem;
namespace pdf = mandua::pdf;
using Catch::Matchers::Message;

void Write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}

std::string Contents(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

}  // namespace

TEST_CASE("a format has the usual value for what it does not say") {
  const auto format = pdf::ReadFormat("{}");
  CHECK(format.paper == "a4");
  CHECK_FALSE(format.landscape);
  CHECK(format.margins == pdf::Margins{22, 22, 22, 22});
  CHECK(format.text_size == 10.5);
  CHECK(format.line_height == 1.45);
  CHECK_FALSE(format.footer);
  CHECK_FALSE(format.contents);
}

TEST_CASE("a format changes what it says") {
  const auto format = pdf::ReadFormat(R"({
    // For the meeting.
    "paper": "letter", "landscape": true, "margin": {"left": 30},
    "font": "Liberation Serif", "code_font": "Liberation Mono",
    "text_size": 12, "line_height": 1.2, "accent": "#AA3300",
    "header": "{title}", "footer": "", "contents": true})");
  CHECK(format.paper == "letter");
  CHECK(format.landscape);
  CHECK(format.margins == pdf::Margins{22, 22, 22, 30});
  CHECK(format.font == "Liberation Serif");
  CHECK(format.code_font == "Liberation Mono");
  CHECK(format.text_size == 12);
  CHECK(format.line_height == 1.2);
  CHECK(format.accent == "#AA3300");
  CHECK(format.header == "{title}");
  CHECK(format.footer == "");
  CHECK(format.contents);
  CHECK(pdf::ReadFormat(R"({"margin": 15})").margins ==
        pdf::Margins{15, 15, 15, 15});
}

TEST_CASE("a format that is wrong says what is wrong") {
  const auto says = [](const char* json, const char* message) {
    CAPTURE(json);
    CHECK_THROWS_MATCHES(static_cast<void>(pdf::ReadFormat(json)),
                         std::runtime_error, Message(message));
  };
  says("", "The format is not valid JSON");
  says("[]", "The format is not valid JSON");
  says(R"({"papel": "a4"})", R"(The format has no "papel")");
  says(R"({"margin": {"side": 9}})", R"(The format has no "margin.side")");
  says(R"({"paper": "A3"})",
       R"("paper" has to be one of: a4, a5, letter, legal, phone)");
  says(R"({"margin": 2})", R"("margin" has to be a number from 5 to 60)");
  says(R"({"margin": {"top": "2"}})",
       R"("margin.top" has to be a number from 5 to 60)");
  says(R"({"text_size": 40})",
       R"("text_size" has to be a number from 7 to 20)");
  says(R"({"line_height": 0})",
       R"("line_height" has to be a number from 1 to 2.5)");
  says(R"({"landscape": 1})", R"("landscape" has to be true or false)");
  says(R"({"font": 1})", R"("font" has to be a text)");
  for (const char* colour : {R"("red")", R"("#12345")", R"("#12345g")", "7"}) {
    says((std::string(R"({"accent": )") + colour + "}").c_str(),
         R"("accent" has to be a colour such as #7048d8)");
  }
}

TEST_CASE("the whole format has every key and changes nothing") {
  const auto text = pdf::UsualFormat();
  const auto format = pdf::ReadFormat(text);
  for (const char* key :
       {"paper", "landscape", "margin", "font", "code_font", "text_size",
        "line_height", "accent", "header", "footer", "contents"}) {
    CAPTURE(key);
    CHECK(text.find('"' + std::string(key) + '"') != std::string::npos);
  }
  CHECK(format.paper == pdf::Format{}.paper);
  CHECK(format.margins == pdf::Margins{});
  CHECK(format.text_size == pdf::Format{}.text_size);
  CHECK(format.line_height == pdf::Format{}.line_height);
  CHECK(format.footer == "{page} / {pages}");
}

TEST_CASE("saving a format keeps the rest of the file") {
  const TemporaryDirectory directory;
  const auto file = directory.Path() / ".mandua" / "pdf.json";
  CHECK(pdf::LoadFormat(directory.Path()).paper == "a4");
  Write(file, R"({"accent": "#112233", "margin": {"left": 30}})");
  auto format = pdf::LoadFormat(directory.Path());
  format.paper = "a5";
  format.footer = "";
  pdf::SaveFormat(directory.Path(), format);
  CHECK(Contents(file) ==
        "{\n  \"accent\": \"#112233\",\n  \"margin\": {\n    \"left\": 30\n  "
        "},\n  \"paper\": \"a5\",\n  \"footer\": \"\"\n}\n");
  format.footer.reset();
  format.margins = {15, 15, 15, 15};
  pdf::SaveFormat(directory.Path(), format);
  const auto again = pdf::LoadFormat(directory.Path());
  CHECK_FALSE(again.footer);
  CHECK(again.margins == pdf::Margins{15, 15, 15, 15});
  CHECK(again.accent == "#112233");
}

TEST_CASE("a wrong format is not replaced, and its file is named") {
  const TemporaryDirectory directory;
  const auto file = directory.Path() / ".mandua" / "pdf.json";
  Write(file, "{oops");
  CHECK_THROWS_AS(pdf::SaveFormat(directory.Path(), {}), std::runtime_error);
  CHECK(Contents(file) == "{oops");
  try {
    static_cast<void>(pdf::LoadFormat(directory.Path()));
    FAIL("it was taken");
  } catch (const std::runtime_error& error) {
    CHECK(std::string(error.what()).find("pdf.json: ") != std::string::npos);
  }
}

TEST_CASE("documents go to the last folder, or the one for documents") {
  const TemporaryDirectory directory;
  const auto& root = directory.Path();
  const auto before = mandua::CurrentPlaces();
  mandua::Places places;
  places.home = root;
  places.config = root / ".config" / "mandua";
  mandua::SetPlaces(places);
  CHECK(mandua::ExportFolder() == root);
  fs::create_directories(root / "Documents");
  CHECK(mandua::ExportFolder() == root / "Documents");
  fs::create_directories(root / "Mis documentos");
  Write(root / ".config" / "user-dirs.dirs",
        "# Written by a desktop\nXDG_DESKTOP_DIR=\"$HOME/x\"\n"
        "XDG_DOCUMENTS_DIR=\"$HOME/Mis documentos\"\n");
  CHECK(pdf::UsualPath("work/Plan de obra") ==
        root / "Mis documentos" / "Plan de obra.pdf");
  mandua::RememberNotesFolder(root / "notes");
  fs::create_directories(root / "out");
  mandua::RememberExportFolder(root / "out");
  CHECK(mandua::ExportFolder() == root / "out");
  CHECK(mandua::NotesFolder() == root / "notes");
  fs::remove_all(root / "out");
  CHECK(mandua::ExportFolder() == root / "Mis documentos");

  CHECK(pdf::PathOf("~/a.pdf", "Plan") == root / "a.pdf");
  CHECK(pdf::PathOf("~", "x/Plan") == root / "Plan.pdf");
  CHECK(pdf::PathOf((root / "Documents").string(), "Plan") ==
        root / "Documents" / "Plan.pdf");
  CHECK(pdf::PathOf((root / "b").string(), "Plan") == root / "b.pdf");
  CHECK(pdf::PathOf((root / "b.PDF").string(), "Plan") == root / "b.PDF");
  mandua::SetPlaces(before);
}

TEST_CASE("a document is for a page, a phone or as the user has set up") {
  const TemporaryDirectory directory;
  const auto& root = directory.Path();
  const auto before = mandua::CurrentPlaces();
  mandua::Places places;
  places.home = root;
  places.config = root / ".config" / "mandua";
  mandua::SetPlaces(places);
  using pdf::Profile;
  CHECK(pdf::LastProfile(root) == Profile::kPage);
  CHECK(pdf::FormatOf(Profile::kCustom, root).paper == "a4");
  const auto phone = pdf::FormatOf(Profile::kPhone, root);
  CHECK(phone.paper == "phone");
  CHECK(phone.text_size < 10);
  CHECK(phone.footer == "");
  // What somebody set up before there was a choice goes on being used.
  Write(root / ".mandua/pdf.json", R"({"paper": "a5"})");
  CHECK(pdf::LastProfile(root) == Profile::kCustom);
  CHECK(pdf::FormatOf(Profile::kCustom, root).paper == "a5");
  CHECK(pdf::FormatOf(Profile::kPage, root).paper == "a4");
  mandua::RememberExportFolder(root);
  mandua::RememberExportProfile("phone");
  CHECK(pdf::LastProfile(root) == Profile::kPhone);
  CHECK(mandua::ExportFolder() == root);
  mandua::RememberExportProfile("of a later version");
  CHECK(pdf::LastProfile(root) == Profile::kCustom);
  // A mistake only matters to who uses it.
  Write(root / ".mandua/pdf.json", R"({"paper": "a9"})");
  CHECK(pdf::FormatOf(Profile::kPhone, root).paper == "phone");
  CHECK_THROWS(pdf::FormatOf(Profile::kCustom, root));
  for (const auto& name : pdf::kProfiles) {
    CHECK(pdf::ProfileOf(name.key) == name.profile);
    CHECK(pdf::NameOf(name.profile).key == name.key);
  }
  CHECK_THROWS_WITH(pdf::ProfileOf("watch"),
                    "\"watch\" has to be one of: page, phone, custom");
  mandua::SetPlaces(before);
}

TEST_CASE("a document is stored whole or not at all") {
  const TemporaryDirectory directory;
  pdf::Document document;
  document.bytes = "new";
  const auto file = directory.Path() / "a.pdf";
  Write(file, "old");
  pdf::Save(file, document);
  CHECK(Contents(file) == "new");
  CHECK_THROWS_AS(pdf::Save(directory.Path() / "no" / "a.pdf", document),
                  std::runtime_error);
  CHECK_FALSE(fs::exists(directory.Path() / "no"));
}

TEST_CASE("pdf: an app without its fonts says so") {
  mandua::pdf::Exporter exporter({});
  CHECK_THROWS_WITH(exporter.Export({{}, "a", "text"}, {}),
                    "The fonts of the app are missing");
}
