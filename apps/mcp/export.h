#pragma once

#include <filesystem>
#include <string>

#include "mcp/server.h"

namespace mandua::mcp {

/** @brief Exports a note with `mandua-pdf`, which is a program of its own so
 * that this one starts fast.
 * @param program That program.
 * @param root Notes directory.
 * @param id Identifier of the note.
 * @return The document.
 * @throws std::runtime_error with what it said, if it failed.
 */
Pdf Export(const std::filesystem::path& program,
           const std::filesystem::path& root, const std::string& id);

}  // namespace mandua::mcp
