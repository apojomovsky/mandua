#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace mandua {

/**
 * @brief Runs `mandua <notes> sync [setup <url> [--allow-http]]`.
 *
 * The token and the passphrase come from MANDUA_TOKEN and MANDUA_PASSPHRASE,
 * or are asked for.
 *
 * @param root Notes directory.
 * @param arguments What follows `sync`.
 * @return The exit status.
 */
int SyncCommand(const std::filesystem::path& root,
                const std::vector<std::string>& arguments);

}  // namespace mandua
