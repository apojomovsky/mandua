#include "mandua/recovery_sheet.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "mandua/notes_folder.h"

#include "test_directory.h"

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;

namespace mandua {

TEST_CASE("recovery sheet: it has the key as it is shown") {
  const std::string key = "01234567-89abcdef";
  const auto sheet = RecoverySheet(key);
  CHECK(sheet.id == "Mandu'a recovery sheet");
  CHECK_THAT(sheet.text, ContainsSubstring("```\n" + key + "\n```"));
  CHECK_THAT(sheet.text, ContainsSubstring("Not beside your devices"));
}

TEST_CASE("recovery sheet: it never goes among the notes nor over another") {
  const TemporaryDirectory directory;
  const auto notes = directory.Path() / "notes";
  fs::create_directories(notes / "work");
  pdf::Exporter exporter({});
  for (const auto& folder : {notes, notes / "work"}) {
    CHECK_THROWS_WITH(
        SaveRecoverySheet(exporter, "key", notes, folder / "a.pdf"),
        ContainsSubstring("outside your notes"));
    CHECK_FALSE(fs::exists(folder / "a.pdf"));
  }
  RememberExportFolder(directory.Path());
  const auto first = RecoverySheetPath();
  CHECK(first == directory.Path() / "Mandu'a recovery sheet.pdf");
  std::ofstream(first) << "of other notes";
  CHECK(RecoverySheetPath() ==
        directory.Path() / "Mandu'a recovery sheet 2.pdf");
}

}  // namespace mandua
