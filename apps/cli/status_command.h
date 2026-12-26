#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace mandua {

/** @brief One line of the report. */
struct Finding {
  /** @brief What it is about, such as `Server`. */
  std::string subject;
  /** @brief How it is. */
  std::string text;
  /** @brief Command or action that fixes it; empty if nothing is wrong. */
  std::string fix;
};

/** @brief Looks at what an AI agent was told to use.
 * @param config Contents of the configuration of Claude Code.
 * @param notes Folder that this program uses.
 * @return What to tell; empty if there is no entry for Mandu'a.
 */
[[nodiscard]] std::optional<Finding> LookAtAgent(
    const std::string& config, const std::filesystem::path& notes);

/** @brief Looks at a folder of notes, its server and the agents here.
 * @param notes Folder.
 * @return Findings in the order to show.
 */
[[nodiscard]] std::vector<Finding> LookAtEverything(
    const std::filesystem::path& notes);

/** @brief Runs `mandua status`.
 * @param notes Folder.
 * @return The exit status: 1 if anything is wrong.
 */
int StatusCommand(const std::filesystem::path& notes);

}  // namespace mandua
