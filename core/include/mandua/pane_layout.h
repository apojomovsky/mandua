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

/** @brief Where a new pane glides in from: a line on the side of the pane it
 * was split from. */
struct GlideOrigin {
  /** @brief Distance from the left side. */
  int x = 0;
  /** @brief Distance from the top. */
  int y = 0;
  /** @brief Width; none along the way it glides. */
  int width = 0;
  /** @brief Height; none along the way it glides. */
  int height = 0;
  /** @brief Whether its end shows first, so it slides in from its start. */
  bool from_end = false;

  /** @brief Compares two origins.
   * @return True if they are the same.
   */
  bool operator==(const GlideOrigin&) const = default;
};

/** @brief Finds where a new pane glides in from.
 * @param x Distance of its final place from the left side.
 * @param y Distance of its final place from the top.
 * @param width Its final width.
 * @param height Its final height.
 * @param side Side of the pane that was split where the new one goes.
 * @return A line on the split, and whether its end shows first.
 */
[[nodiscard]] GlideOrigin NewPaneOrigin(int x, int y, int width, int height,
                                        DropZone side);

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

/** @brief Remembers the open notes and their arrangement.
 * @param root Notes directory.
 * @param session Open notes.
 * @throws std::runtime_error if they cannot be written.
 */
void SaveSession(const std::filesystem::path& root, const Session& session);

}  // namespace mandua
