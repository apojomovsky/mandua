#pragma once

#include <wx/string.h>

#include <filesystem>
#include <functional>

namespace mandua::gui {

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
