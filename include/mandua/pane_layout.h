#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace mandua {

/** @brief Where something dropped on a pane goes. */
enum class DropZone {
  /** @brief Into the pane itself. */
  kCenter,
  /** @brief Into a new pane on the left. */
  kLeft,
  /** @brief Into a new pane on the right. */
  kRight,
  /** @brief Into a new pane above. */
  kTop,
  /** @brief Into a new pane below. */
  kBottom,
};

/** @brief Finds the drop zone at a point of a pane.
 * @param x Distance from the left side.
 * @param y Distance from the top.
 * @param width Pane width.
 * @param height Pane height.
 * @return Zone of the nearest side, or the centre when all are far.
 */
[[nodiscard]] DropZone ZoneAt(int x, int y, int width, int height);

/** @brief A pane with tabs, or a split into two layouts. */
struct PaneLayout {
  /** @brief What a layout is made of. */
  enum class Kind {
    /** @brief A pane with tabs. */
    kTabs,
    /** @brief Two parts side by side. */
    kColumns,
    /** @brief Two parts, one above the other. */
    kRows,
  };

  /** @brief Kind of layout. */
  Kind kind = Kind::kTabs;
  /** @brief For splits, thousandths of the space given to the first part. */
  int share = 500;
  /** @brief For splits, exactly two parts. */
  std::vector<PaneLayout> parts;
  /** @brief For panes, note identifiers in tab order. */
  std::vector<std::string> notes;
  /** @brief For panes, the identifier of the visible note. */
  std::string shown;

  /** @brief Compares two layouts.
   * @return True if they are the same.
   */
  bool operator==(const PaneLayout&) const = default;
};

/** @brief The notes that are open and how they are arranged. */
struct Session {
  /** @brief Panes and their notes. */
  PaneLayout layout;
  /** @brief Identifier of the note being edited; empty if none is open. */
  std::string focused;

  /** @brief Compares two sessions.
   * @return True if they are the same.
   */
  bool operator==(const Session&) const = default;
};

/** @brief Reads the notes that were open last time.
 * @param root Notes directory.
 * @return Open notes; a damaged arrangement becomes a single pane.
 */
[[nodiscard]] Session LoadSession(const std::filesystem::path& root);

/** @brief Lists the notes of all panes.
 * @param layout Arrangement.
 * @return Identifiers in tab order, pane after pane.
 */
[[nodiscard]] std::vector<std::string> OpenNotes(const PaneLayout& layout);

/** @brief Updates an arrangement for an interface that shows no panes.
 * @param session Arrangement before. Notes stay in their pane, and a pane left
 * empty gives its space to its neighbour.
 * @param notes Notes that are open now; new ones join the focused pane.
 * @param focused Note shown, one of `notes`, or empty if there are none.
 * @return Arrangement holding exactly those notes.
 */
[[nodiscard]] Session WithNotes(Session session,
                                const std::vector<std::string>& notes,
                                const std::string& focused);

/** @brief Remembers the open notes and their arrangement.
 * @param root Notes directory.
 * @param session Open notes.
 * @throws std::runtime_error if they cannot be written.
 */
void SaveSession(const std::filesystem::path& root, const Session& session);

}  // namespace mandua
