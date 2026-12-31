#pragma once

#include <filesystem>
#include <string_view>

#include "mandua/pdf.h"

namespace mandua {

/** @brief Writes the page to keep on paper, with the recovery key and how to
 * use it.
 * @param key Recovery key, as it is shown.
 * @return The page as a note, whose name is that of the file.
 */
[[nodiscard]] pdf::Source RecoverySheet(std::string_view key);

/** @brief Gets where the page goes if nobody says otherwise.
 * @return A PDF file in ExportFolder() that is not there yet, as an older one
 * may be of other notes.
 */
[[nodiscard]] std::filesystem::path RecoverySheetPath();

/** @brief Stores the page as a PDF file that only this user can read.
 * @param exporter Makes the document.
 * @param key Recovery key, as it is shown.
 * @param root Notes directory.
 * @param file Where to; replaced if it is there.
 * @throws std::runtime_error if it is inside the notes, where it would be
 * synchronized, or if it cannot be written.
 */
void SaveRecoverySheet(pdf::Exporter& exporter, std::string_view key,
                       const std::filesystem::path& root,
                       const std::filesystem::path& file);

}  // namespace mandua
