#pragma once

#include <wx/string.h>

#include <filesystem>
#include <functional>

namespace mandua::gui {

/** @brief Gets the path a file of the notes has outside a container.
 *
 * `MANDUA_HOST_NOTES` tells where the notes directory really is, when the app
 * sees it somewhere else.
 * @param root Notes directory as the app sees it.
 * @param relative Path below it; may be empty.
 * @return Absolute path for the user and other programs.
 */
[[nodiscard]] std::filesystem::path HostPath(
    const std::filesystem::path& root, const std::filesystem::path& relative);

/** @brief What a file manager should show. */
enum class Reveal {
  /** @brief The folder holding a file, with the file selected. */
  kContaining,
  /** @brief The contents of a folder. */
  kFolder,
};

/** @brief Shows a file or folder in the system's file manager.
 *
 * Returns at once; the file manager may take a while to start.
 * @param path Path as returned by HostPath.
 * @param reveal How to show it.
 * @param failed Called on the main thread with the reason if it cannot.
 */
void ShowInFileManager(const std::filesystem::path& path, Reveal reveal,
                       std::function<void(const wxString&)> failed);

}  // namespace mandua::gui
