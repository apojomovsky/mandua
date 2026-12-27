#include "pdf/pdf_command.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/notes_folder.h"
#include "mandua/pdf.h"

#include "test_directory.h"

namespace {

namespace fs = std::filesystem;

struct Outcome {
  int status = 0;
  std::string output;
  std::string messages;
};

Outcome Run(const std::vector<std::string>& words) {
  std::ostringstream output;
  std::ostringstream messages;
  const auto program = fs::read_symlink("/proc/self/exe").parent_path();
  Outcome outcome;
  outcome.status = mandua::PdfCommand(words, mandua::pdf::FontsOf(program),
                                      output, messages);
  outcome.output = output.str();
  outcome.messages = messages.str();
  return outcome;
}

std::string Contents(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

// A folder of notes, which is the one of the user, and another for documents.
class Desk {
 public:
  Desk() {
    fs::create_directories(Notes() / ".mandua");
    fs::create_directories(Out());
    Put("work/Plan", "# Plan\n\nSome text.\n");
    mandua::RememberNotesFolder(Notes());
    mandua::RememberExportFolder(Out());
  }

  fs::path Notes() const { return directory_.Path() / "notes"; }
  fs::path Out() const { return directory_.Path() / "out"; }
  void Put(const std::string& id, const std::string& text) const {
    const auto file = Notes() / (id + ".md");
    fs::create_directories(file.parent_path());
    std::ofstream(file) << text;
  }

 private:
  TemporaryDirectory directory_;
};

}  // namespace

TEST_CASE("a note goes to the usual folder") {
  const Desk desk;
  const auto outcome = Run({"plan"});
  CHECK(outcome.status == 0);
  CHECK(outcome.messages.empty());
  CHECK(outcome.output == (desk.Out() / "Plan.pdf").string() + ", 1 page\n");
  CHECK(Contents(desk.Out() / "Plan.pdf").starts_with("%PDF-"));
}

TEST_CASE("a file that exists is replaced only if it was said") {
  const Desk desk;
  const auto file = desk.Out() / "Plan.pdf";
  std::ofstream(file) << "mine";
  const auto refused = Run({"work/Plan"});
  CHECK(refused.status == 1);
  CHECK(refused.messages ==
        "mandua: " + file.string() + " exists; --force replaces it\n");
  CHECK(Contents(file) == "mine");
  CHECK(Run({"--force", "work/Plan"}).status == 0);
  CHECK(Contents(file).starts_with("%PDF-"));
}

TEST_CASE("the document can go anywhere") {
  const Desk desk;
  const auto there = desk.Notes().parent_path();
  CHECK(Run({"Plan", (there / "other").string()}).status == 0);
  CHECK(fs::exists(there / "other.pdf"));
  CHECK(Run({"Plan", there.string()}).status == 0);
  CHECK(fs::exists(there / "Plan.pdf"));
  const auto piped = Run({"Plan", "-"});
  CHECK(piped.status == 0);
  CHECK(piped.output.starts_with("%PDF-"));
  const auto lost = Run({"Plan", (there / "no" / "a.pdf").string()});
  CHECK(lost.status == 1);
  CHECK(lost.messages.find("There is no folder") != std::string::npos);
}

TEST_CASE("a note can be a file of any folder") {
  const Desk desk;
  const TemporaryDirectory other;
  const auto file = other.Path() / "Letter.md";
  std::ofstream(file) << "Dear all";
  CHECK(Run({file.string()}).status == 0);
  CHECK(fs::exists(desk.Out() / "Letter.pdf"));
  CHECK_FALSE(fs::exists(other.Path() / ".mandua"));
  // With pictures and format of its notes, if it has them.
  CHECK(Run({(desk.Notes() / "work" / "Plan.md").string()}).status == 0);
  CHECK(fs::exists(desk.Out() / "Plan.pdf"));
  std::ofstream(other.Path() / "Other.md") << "Other";
  CHECK(Run({"--notes", other.Path().string(), "Other"}).status == 0);
}

TEST_CASE("a format can be given, and one that is wrong stops it") {
  const Desk desk;
  desk.Put("Long", [] {
    std::string text;
    for (int i = 0; i < 60; ++i) text += "Paragraph.\n\n";
    return text;
  }());
  const auto usual = Run({"Long", "--force"});
  const auto format = desk.Notes().parent_path() / "small.json";
  std::ofstream(format) << R"({"paper": "a5"})";
  const auto small = Run({"Long", "--force", "--format", format.string()});
  CHECK(usual.output != small.output);
  const auto phone = Run({"Long", "--force", "--for", "phone"});
  CHECK(phone.output != usual.output);
  CHECK(Run({"Long", "--force", "--for", "page"}).output == usual.output);
  CHECK(Run({"Long", "--force", "--for", "watch"}).status == 1);
  std::ofstream(desk.Notes() / ".mandua" / "pdf.json") << R"({"papel": 1})";
  const auto wrong = Run({"Plan"});
  CHECK(wrong.status == 1);
  CHECK(wrong.messages.find(R"(The format has no "papel")") !=
        std::string::npos);
  CHECK_FALSE(fs::exists(desk.Out() / "Plan.pdf"));
  CHECK(Run({"Plan", "-", "--for", "phone"}).status == 0);
  CHECK(Run({"Plan", "--format", format.string()}).status == 0);
  CHECK(Run({"Plan", "--format", "/nowhere.json"}).status == 1);
}

TEST_CASE("what is not as expected is told") {
  const Desk desk;
  desk.Put("Odd", "```mermaid\nflowchart LR\n  A --\n```\n\n![x](no.png)\n");
  const auto outcome = Run({"Odd"});
  CHECK(outcome.status == 0);
  CHECK(outcome.messages.find("Not a valid diagram") != std::string::npos);
  CHECK(outcome.messages.find("no.png could not be shown") !=
        std::string::npos);
  std::ofstream(desk.Notes() / ".mandua" / "pdf.json")
      << R"({"font": "Nowhere Sans"})";
  const auto font = Run({"Plan"});
  CHECK(font.status == 1);
  CHECK(font.messages == "mandua: The font Nowhere Sans is not installed\n");
}

TEST_CASE("arguments that make no sense are refused") {
  const Desk desk;
  CHECK(Run({}).status == 2);
  CHECK(Run({"a", "b", "c"}).status == 2);
  CHECK(Run({"--defaults", "a"}).status == 2);
  CHECK(Run({"Plan", "--colour"}).status == 2);
  CHECK(Run({"Plan", "--format"}).status == 2);
  const auto lost = Run({"Nowhere"});
  CHECK(lost.status == 1);
  CHECK(lost.messages == "mandua: Note not found: Nowhere\n");
  CHECK(Run({"help"}).output.starts_with("Exports a note"));
  const auto defaults = Run({"--defaults"});
  CHECK(defaults.output == mandua::pdf::UsualFormat());
}
