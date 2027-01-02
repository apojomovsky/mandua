#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <ftxui/screen/box.hpp>

#include "mandua/edit_session.h"
#include "mandua/markdown.h"
#include "mandua/pane_layout.h"

#include "terminal/editor.h"
#include "terminal/preview.h"

namespace mandua {

/** @brief An open note, with its editor and rendered view. */
struct Tab {
  /** @brief Makes a tab without a note.
   * @param workspace Notes.
   * @param its_editor Editor that shows the note.
   */
  Tab(Workspace& workspace, std::shared_ptr<Editor> its_editor)
      : session(workspace), editor(std::move(its_editor)) {}

  /** @brief The note as it is on disk. */
  EditSession session;
  /** @brief The note as it is being edited. */
  std::shared_ptr<Editor> editor;
  /** @brief Text that `blocks` was made of. */
  std::string parsed;
  /** @brief The note, ready to be rendered. */
  std::vector<markdown::Block> blocks;
  /** @brief Targets of its links that lead to no note. */
  std::set<std::string> missing;
  /** @brief What can be clicked in the rendered note. */
  PreviewTargets targets;
  /** @brief Where the rendered note was drawn. */
  ftxui::Box view_box{0, -1, 0, -1};
  /** @brief Where its end was drawn; empty if it did not show. */
  ftxui::Box end_box{0, -1, 0, -1};
  /** @brief First row of the rendered note that shows. */
  int scroll = 0;
  /** @brief Byte that it was last brought to, and the row that was then first.
   */
  std::pair<std::size_t, int> brought{0, 0};
  /** @brief Whether the tab stays, instead of being taken by the next note. */
  bool kept = false;
  /** @brief Whether the rendered note shows beside its source. */
  bool beside = false;
};

/** @brief A pane with tabs, or a split into two of them. */
struct Pane {
  /** @brief Kind of pane or split. */
  PaneLayout::Kind kind = PaneLayout::Kind::kTabs;
  /** @brief For splits, thousandths of the space given to the first part. */
  int share = 500;
  /** @brief Split this is a part of, if any. */
  Pane* parent = nullptr;
  /** @brief For splits, the left or upper part. */
  std::unique_ptr<Pane> first;
  /** @brief For splits, the right or lower part. */
  std::unique_ptr<Pane> second;
  /** @brief For panes, the open notes in order. */
  std::vector<std::unique_ptr<Tab>> tabs;
  /** @brief The tab that shows, if there is any. */
  Tab* shown = nullptr;
  /** @brief Where it was last drawn. */
  ftxui::Box box{0, -1, 0, -1};
  /** @brief For splits, where the line between the parts was drawn. */
  ftxui::Box bar{0, -1, 0, -1};
  /** @brief Where the tabs were drawn, from `first_tab` on. */
  std::vector<ftxui::Box> tab_boxes;
  /** @brief The first tab that fitted. */
  std::size_t first_tab = 0;
  /** @brief Column of the sign that closes the shown tab. */
  int close_x = -1;
};

/** @brief Fewest columns of a pane. */
inline constexpr int kPaneColumns = 12;
/** @brief Fewest rows of a pane, its tabs included. */
inline constexpr int kPaneRows = 6;

/** @brief Lists the panes that have tabs.
 * @param pane Where to look.
 * @return Panes from left to right and top to bottom.
 */
[[nodiscard]] std::vector<Pane*> Leaves(Pane& pane);

/** @brief Tells whether a pane is part of another.
 * @param whole Pane or split.
 * @param part Pane to look for.
 * @return True if it is, or if both are the same.
 */
[[nodiscard]] bool Holds(const Pane& whole, const Pane& part);

/** @brief Adds an empty pane beside another, which keeps its address.
 * @param root The outermost pane.
 * @param pane Pane that gives half of its space.
 * @param side Where the new one goes; not the centre.
 * @return The new pane.
 */
Pane& SplitPane(std::unique_ptr<Pane>& root, Pane& pane, DropZone side);

/** @brief Removes a pane and gives its space to its neighbour.
 * @param root The outermost pane.
 * @param pane Pane to destroy; part of a split.
 * @return The neighbour, or its first pane.
 */
Pane& ClosePane(std::unique_ptr<Pane>& root, Pane& pane);

/** @brief Takes a tab out of its pane, which shows the next one.
 * @param pane Pane that has the tab.
 * @param tab Tab to take.
 * @return The tab.
 */
std::unique_ptr<Tab> TakeTab(Pane& pane, const Tab& tab);

/** @brief Works out the size of the first part of a split.
 * @param pane A split.
 * @param length Columns or rows of both parts, without the line.
 * @return Its columns or rows, or an empty optional if two do not fit.
 */
[[nodiscard]] std::optional<int> FirstPart(const Pane& pane, int length);

/** @brief Tells whether a pane can be split.
 * @param pane Pane as it was last drawn.
 * @param side Where the new one would go.
 * @return True if both have room, or the pane was not drawn yet.
 */
[[nodiscard]] bool CanSplit(const Pane& pane, DropZone side);

/** @brief Describes the notes worth opening again.
 * @param pane Pane or split.
 * @param previews Whether tabs that are not kept count.
 * @return Arrangement without empty panes, or an empty optional if all are.
 */
[[nodiscard]] std::optional<PaneLayout> Describe(const Pane& pane,
                                                 bool previews);

}  // namespace mandua
