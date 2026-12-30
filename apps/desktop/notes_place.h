#pragma once

#include <wx/window.h>

#include <filesystem>
#include <optional>

namespace mandua::gui {

/** @brief Asks for another folder of notes, and remembers it.
 * @param parent Window behind; may be null.
 * @return The folder, or nothing if none was chosen.
 * @throws std::exception if it is not one for notes.
 */
std::optional<std::filesystem::path> AskForFolder(wxWindow* parent);

/** @brief Waits until there are notes to open, asking while they are missing.
 * @param root Folder of notes.
 * @return That folder or another one, or nothing to leave.
 */
std::optional<std::filesystem::path> FindFolder(std::filesystem::path root);

}  // namespace mandua::gui
