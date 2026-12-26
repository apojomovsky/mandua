#pragma once

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace mandua {

/** @brief Exports a note, as `mandua pdf` says.
 *
 * `<note> [file]` with `--notes <folder>`, `--format <file>`, `--force`, or
 * only `--defaults`. The note is an identifier, a name that is clear, or a file
 * of any folder. With `-` as the file, the document goes to `output`.
 * @param words Arguments.
 * @param fonts Font files.
 * @param output What was asked for.
 * @param messages What went wrong or not as expected.
 * @return Exit status: 0, 1 if it failed, or 2 if the arguments are wrong.
 */
int PdfCommand(const std::vector<std::string>& words,
               const std::vector<std::filesystem::path>& fonts,
               std::ostream& output, std::ostream& messages);

}  // namespace mandua
