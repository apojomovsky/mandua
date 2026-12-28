#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

#include "mandua/language.h"

namespace mandua {

/** @brief What a copy of the notes has. */
struct Copied {
  /** @brief How many notes. */
  std::size_t notes = 0;
  /** @brief How many other files, such as pictures. */
  std::size_t others = 0;
};

/** @brief What came back from a copy. */
struct BroughtBack {
  /** @brief Notes that were not there. */
  std::size_t notes = 0;
  /** @brief Other files that were not there. */
  std::size_t others = 0;
  /** @brief Of all those, how many were put beside a different one. */
  std::size_t beside = 0;
  /** @brief Files that were there already, with the same contents. */
  std::size_t same = 0;
};

/** @brief Says what a copy has, in the language in use.
 * @param copied What SaveCopy() gave.
 * @param file Where it is, as people write it; empty to leave it out.
 * @return A sentence.
 */
[[nodiscard]] std::string Told(const Copied& copied, std::string_view file);

/** @brief Says what came back, in the language in use.
 * @param brought What BringBackCopy() gave.
 * @return One or more sentences.
 */
[[nodiscard]] std::string Told(const BroughtBack& brought);

/** @brief What people should know of the file, as an English text. */
inline constexpr const char* kCopyWarning = Mark(
    "Whoever opens this file can read your notes. Keep it somewhere other "
    "than this device.");

/** @brief Gets where a copy goes if nobody says otherwise.
 * @return A file with the date of today, in the folder used for exports.
 */
[[nodiscard]] std::filesystem::path UsualCopyPath();

/** @brief Understands where somebody wants a copy.
 * @param typed What they wrote, which can begin with `~`, name only a folder or
 * lack the extension.
 * @return Whole path of the file.
 */
[[nodiscard]] std::filesystem::path CopyPathOf(std::string_view typed);

/** @brief Writes all notes and their files to one, which is a plain `.zip`.
 *
 * What is hidden, such as settings and the trash, is left out.
 * @param root Notes directory.
 * @param file Where to; replaced if it is there, and never left half written.
 * @return What it has.
 * @throws std::runtime_error if it is inside the notes, its folder does not
 * exist, or something cannot be read or written.
 */
Copied SaveCopy(const std::filesystem::path& root,
                const std::filesystem::path& file);

/** @brief Adds what a copy has to the notes, and never replaces any.
 *
 * What differs from the one that is there is put beside it, as `Name copy`.
 * @param root Notes directory.
 * @param file A file by SaveCopy().
 * @return What was added.
 * @throws std::runtime_error if it is not such a file or is damaged, in which
 * case nothing was added; or if something cannot be written.
 */
BroughtBack BringBackCopy(const std::filesystem::path& root,
                          const std::filesystem::path& file);

}  // namespace mandua
