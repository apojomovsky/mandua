#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/finder.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief A row of what a search in the list of notes found. */
struct SearchRow {
  /** @brief Note identifier. */
  std::string id;
  /** @brief Which of the rows of its note it is; 0 for that of its name. */
  std::size_t line = 0;
  /** @brief The name of the note, a line with the words, or how many more there
   * are. */
  MarkedText text;
  /** @brief Its folder, beside its name; empty at the top level. */
  std::string folder;
  /** @brief Byte of the note to open it at, if that is known. */
  std::optional<std::size_t> at;
};

/** @brief Describes the notes that a search found.
 *
 * Each has a row with its name and some below with its first lines that have
 * the most words. Of a great many notes, only the first have their lines.
 * @param workspace Notes that were searched.
 * @param query What was searched.
 * @param ids The notes found, in order, as Workspace::Listed() gives them.
 * @return The rows to show.
 * @throws std::runtime_error if the index cannot be read.
 */
[[nodiscard]] std::vector<SearchRow> SearchRows(
    Workspace& workspace, std::string_view query,
    const std::vector<std::string>& ids);

/** @brief Finds where to open a note that a search found, for a row that does
 * not know it.
 * @param workspace Notes that were searched.
 * @param query What was searched.
 * @param id Note identifier.
 * @return Byte of its first line found; nothing if only its name was.
 * @throws std::runtime_error if the index cannot be read.
 */
[[nodiscard]] std::optional<std::size_t> PlaceFound(Workspace& workspace,
                                                    std::string_view query,
                                                    const std::string& id);

}  // namespace mandua
