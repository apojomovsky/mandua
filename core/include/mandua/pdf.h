#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/diagram.h"
#include "mandua/language.h"

namespace mandua::pdf {

/** @brief Space around the text of a page, in millimetres. */
struct Margins {
  /** @brief Above. */
  double top = 22;
  /** @brief At the right. */
  double right = 22;
  /** @brief Below. */
  double bottom = 22;
  /** @brief At the left. */
  double left = 22;
  /** @brief Compares all sides. */
  bool operator==(const Margins&) const = default;
};

/** @brief How a document looks. */
struct Format {
  /** @brief Paper: one of kPapers. */
  std::string paper = "a4";
  /** @brief Whether pages are wider than tall. */
  bool landscape = false;
  /** @brief Space around the text. */
  Margins margins;
  /** @brief Installed font for text, or empty for the usual one. */
  std::string font;
  /** @brief Installed font for code, or empty for the usual one. */
  std::string code_font;
  /** @brief Size of text in points; headings follow. */
  double text_size = 10.5;
  /** @brief Height of lines, in sizes of the text. */
  double line_height = 1.45;
  /** @brief Colour of links and quotes as `#rrggbb`, or empty for the app's. */
  std::string accent;
  /** @brief What goes above each page, with `{title}`, `{date}`, `{page}` and
   * `{pages}`. */
  std::string header;
  /** @brief The same below each page. If it was not chosen, it is the number of
   * the page, unless there is only one. */
  std::optional<std::string> footer;
  /** @brief Whether a table of contents goes first. */
  bool contents = false;
};

/** @brief Papers to choose from, the usual one first. The last is as large as
 * the screen of a phone. */
inline constexpr std::string_view kPapers[] = {"a4", "a5", "letter", "legal",
                                               "phone"};

/** @brief What a document is for. */
enum class Profile {
  /** @brief Printing, or a large screen. */
  kPage,
  /** @brief Reading on a phone held upright. */
  kPhone,
  /** @brief What the user has set up in `.mandua/pdf.json`. */
  kCustom,
};

/** @brief How a profile is written and shown. */
struct ProfileName {
  /** @brief The profile. */
  Profile profile;
  /** @brief Name in commands and files. */
  std::string_view key;
  /** @brief Name for people, to be translated. */
  const char* title;
  /** @brief What it is for, to be translated. */
  const char* about;
};

/** @brief All profiles, in the order they are offered. */
inline constexpr ProfileName kProfiles[] = {
    {Profile::kPage, "page", Mark("Page"), Mark("to print, or for a computer")},
    {Profile::kPhone, "phone", Mark("Phone"), Mark("to read on a phone")},
    {Profile::kCustom, "custom", Mark("Custom"), Mark("as in the settings")},
};

/** @brief Gets the names of a profile.
 * @param profile The profile.
 * @return Its names.
 */
[[nodiscard]] const ProfileName& NameOf(Profile profile);

/** @brief Understands the name of a profile.
 * @param key As in ProfileName::key.
 * @return The profile.
 * @throws std::runtime_error if there is no such profile, naming all.
 */
[[nodiscard]] Profile ProfileOf(std::string_view key);

/** @brief Gets the profile to offer first.
 * @param root Notes directory.
 * @return The last one used on this device. If none was, the custom one if the
 * user has set something up, or else that for pages.
 */
[[nodiscard]] Profile LastProfile(const std::filesystem::path& root);

/** @brief Reads a format, in which everything is optional.
 * @param json JSON object, as in `.mandua/pdf.json`.
 * @return The format, with the usual values for what it does not have.
 * @throws std::runtime_error naming the key or value that is wrong.
 */
[[nodiscard]] Format ReadFormat(std::string_view json);

/** @brief Reads the format of a notes directory.
 * @param root Notes directory.
 * @return The one in `.mandua/pdf.json`, or the usual one if there is none.
 * @throws std::runtime_error if there is one that is wrong.
 */
[[nodiscard]] Format LoadFormat(const std::filesystem::path& root);

/** @brief Gets the format of a profile.
 * @param profile The profile.
 * @param root Notes directory, for the custom one.
 * @return The format.
 * @throws std::runtime_error if it is the custom one and has something wrong.
 */
[[nodiscard]] Format FormatOf(Profile profile,
                              const std::filesystem::path& root);

/** @brief Changes what the settings of the apps offer in the format of a notes
 * directory: paper, margins, size of text, page numbers and contents.
 * @param root Notes directory.
 * @param format Where to take them from; the rest of the file stays.
 * @throws std::runtime_error if the file is wrong or cannot be written.
 */
void SaveFormat(const std::filesystem::path& root, const Format& format);

/** @brief Gets a whole file to start from.
 * @return JSON with every key and its usual value.
 */
[[nodiscard]] std::string UsualFormat();

/** @brief What to export. */
struct Source {
  /** @brief Notes directory, where pictures are. */
  std::filesystem::path root;
  /** @brief Identifier of the note, which also gives the title. */
  std::string id;
  /** @brief Contents, saved or not. */
  std::string text;
};

/** @brief A document that is ready. */
struct Document {
  /** @brief The PDF file. */
  std::string bytes;
  /** @brief How many pages it has. */
  int pages = 0;
  /** @brief What is not as the user would expect, such as a diagram that could
   * not be drawn. */
  std::vector<std::string> problems;
};

/** @brief Gets where a note goes if nobody says otherwise.
 * @param id Identifier of the note.
 * @return `<ExportFolder()>/<name of the note>.pdf`.
 */
[[nodiscard]] std::filesystem::path UsualPath(std::string_view id);

/** @brief Understands where somebody wants a file.
 * @param typed What they wrote, which can begin with `~`, name only a folder or
 * lack the extension.
 * @param id Identifier of the note.
 * @return Whole path of the file.
 */
[[nodiscard]] std::filesystem::path PathOf(std::string_view typed,
                                           std::string_view id);

/** @brief Stores a document, and never half of it.
 * @param file Where to; replaced if it is there.
 * @param document The document.
 * @throws std::runtime_error if its folder does not exist or it cannot be
 * written.
 */
void Save(const std::filesystem::path& file, const Document& document);

/** @brief Finds the fonts that are installed with a program.
 * @param program Folder of the program.
 * @return Font files in its folder `fonts`, in order.
 */
[[nodiscard]] std::vector<std::filesystem::path> FontsOf(
    const std::filesystem::path& program);

/** @brief Makes documents, remembering what it learns about the fonts. */
class Exporter {
 public:
  /** @brief Gets ready, without doing any work yet.
   * @param fonts Font files: a family for text and one of fixed width. Those of
   * the system are used for letters that they lack.
   */
  explicit Exporter(std::vector<std::filesystem::path> fonts);
  ~Exporter();
  Exporter(const Exporter&) = delete;
  Exporter& operator=(const Exporter&) = delete;

  /** @brief Turns a note into a document.
   * @param source The note.
   * @param format How it looks.
   * @return The document.
   * @throws std::runtime_error if it cannot be made, such as when a font of the
   * format is not installed.
   */
  [[nodiscard]] Document Export(const Source& source, const Format& format);

 private:
  class Engine;
  std::vector<std::filesystem::path> fonts_;
  Diagrams diagrams_;
  std::unique_ptr<Engine> engine_;
};

}  // namespace mandua::pdf
