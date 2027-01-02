#pragma once

#include <wx/scrolwin.h>
#include <wx/timer.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <vector>

#include "mandua/text.h"

#include "desktop/icons.h"
#include "desktop/scroll.h"
#include "desktop/theme.h"

namespace mandua::gui {

/** @brief One row of a note list. */
struct ListItem {
  /** @brief What a row stands for. */
  enum class Kind { kNote, kFolder, kCreate, kHeading, kMore };

  /** @brief Kind of row. */
  Kind kind = Kind::kNote;
  /** @brief Note identifier, folder path or name to create. */
  wxString key;
  /** @brief Main text. */
  wxString label;
  /** @brief Secondary text drawn on the right. */
  wxString detail;
  /** @brief Whether that text is a warning. */
  bool warns = false;
  /** @brief Whether the detail goes when the name has no room. */
  bool yields = false;
  /** @brief Indentation level. */
  int depth = 0;
  /** @brief For folders, whether the contents are shown. */
  bool expanded = true;
  /** @brief Characters of the label to highlight. */
  std::vector<Span> marks = {};
  /** @brief Text drawn after the label, dimmed. */
  wxString line = {};
  /** @brief Characters of that text to highlight. */
  std::vector<Span> line_marks = {};
  /** @brief Byte of the note to open it at, if not at its beginning. */
  std::optional<std::size_t> at = {};
  /** @brief Line of the note to open it at, from 1; 0 if not by line. */
  std::size_t number = 0;
  /** @brief Drawing before the label. */
  std::optional<Icon> icon = {};
};

/** @brief Flat, keyboard and mouse driven list of notes and folders. */
class NoteList : public wxScrolledCanvas {
 public:
  /** @brief Reactions to user input; unset entries are ignored. */
  struct Handlers {
    /** @brief A note was clicked or reached by keyboard. When unset, clicking
     * activates. */
    std::function<void(const ListItem&)> select;
    /** @brief Enter or a double click, or any click on a folder. */
    std::function<void(const ListItem&)> activate;
    /** @brief Deletion of the selected row was requested. */
    std::function<void(const ListItem&)> remove;
    /** @brief A context menu was requested for a row, or `nullptr` for the
     * empty area. */
    std::function<void(const ListItem*)> menu;
    /** @brief A row is being dragged; receives the pointer on the screen. */
    std::function<void(const ListItem&, const wxPoint&)> drag;
    /** @brief A dragged row was released there. */
    std::function<void(const ListItem&, const wxPoint&)> drop;
    /** @brief A drag was interrupted. */
    std::function<void()> cancel;
    /** @brief A row was clicked with Ctrl, or with Shift for all up to it. */
    std::function<void(const ListItem&, bool)> pick = nullptr;
    /** @brief Another key was pressed; false if it does nothing. */
    std::function<bool(const wxKeyEvent&)> key = nullptr;
    /** @brief A dragged row stays over a folded folder. */
    std::function<void(const ListItem&)> unfold = nullptr;
  };

  /** @brief Creates an empty list.
   * @param parent Owning window.
   * @param background Theme colour of the background.
   */
  NoteList(wxWindow* parent, wxColour Theme::* background);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

  /** @brief Gets the selected row.
   * @return The row, or `nullptr`.
   */
  [[nodiscard]] const ListItem* Current() const;

  /** @brief Sets the input handlers.
   * @param handlers New handlers.
   */
  void SetHandlers(Handlers handlers);

  /** @brief Lets several notes be chosen, with Ctrl or Shift. */
  void AllowSeveral() { several_ = true; }

  /** @brief Gets the notes chosen together.
   * @return Their keys in order; none unless there are two at least.
   */
  [[nodiscard]] std::vector<wxString> Chosen() const;

  /** @brief Finds what is left to select once some rows go away.
   * @param gone Keys of notes that go.
   * @return The row after the selected one, or else the one before; nothing if
   * no other is left.
   */
  [[nodiscard]] std::optional<ListItem> Neighbour(
      const std::vector<wxString>& gone) const;

  /** @brief Replaces the rows and stays where it was scrolled, unless another
   * note is highlighted now.
   * @param items New rows.
   * @param selected Key of the note to highlight; may be absent.
   */
  void Replace(std::vector<ListItem> items, const wxString& selected);

  /** @brief Tells whether the highlighted row can be seen.
   * @return False also without any.
   */
  [[nodiscard]] bool InSight() const;

  /** @brief Gets the first row that is not a heading.
   * @return The row, or `nullptr`. */
  [[nodiscard]] const ListItem* First() const;

  /** @brief Tells how far it is scrolled.
   * @return Pixels above what is seen. */
  [[nodiscard]] int Top() const { return GetViewStart().y; }

  /** @brief Scrolls at once.
   * @param top Pixels to leave above, as from Top(). */
  void ScrollTo(int top);

  /** @brief Scrolls to the highlighted row, if there is one. */
  void RevealSelected();

  /** @brief Replaces the rows.
   * @param items New rows.
   * @param selected Key of the note to highlight; may be absent.
   */
  void SetItems(std::vector<ListItem> items, const wxString& selected);

  /** @brief Highlights a row already in the list, without reporting it.
   * @param key Key of the row.
   * @param kind Kind of the row; a folder may share its key with a note.
   * @return False if no row holds it, leaving the selection unchanged.
   */
  bool Select(const wxString& key, ListItem::Kind kind = ListItem::Kind::kNote);

  /** @brief Highlights no row. */
  void Deselect();

  /** @brief Finds the folder at a point: the row there, or the one holding it.
   * @param point Position on the screen.
   * @return Folder path, empty for the top level; nothing outside the list.
   */
  [[nodiscard]] std::optional<wxString> FolderAt(const wxPoint& point) const;

  /** @brief Highlights a folder and its contents as the target of a drag.
   * @param folder Folder path, empty for the whole list; nothing to stop.
   */
  void Mark(std::optional<wxString> folder);

  /** @brief Moves the selection and reports it.
   * @param delta Rows to move; clamped to the list.
   */
  void Move(int delta);

  /** @brief Moves the selection past headings and around the ends.
   * @param delta 1 for the next row, -1 for the one before.
   */
  void Step(int delta);

  /** @brief Activates the selected row, if any. */
  void Activate();

  /** @brief Tells where the menu that was requested goes.
   * @return Place on the screen, below the row; none if it goes at the pointer.
   */
  [[nodiscard]] wxPoint MenuPlace() const { return menu_place_; }

 private:
  bool InSidebar() const { return background_ == &Theme::sidebar; }
  int RowHeight() const;
  void Measure();
  void Reveal(int row);
  int RowAt(int y) const;
  void Paint();
  void DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const;
  void HandleKey(wxKeyEvent& event);
  void Press(const wxMouseEvent& event);
  void Release(const wxMouseEvent& event);
  void Point(const wxMouseEvent& event);
  void Interrupt();
  int RowAt(const wxMouseEvent& event) const { return RowAt(event.GetY()); }
  bool Selected() const;
  bool IsHeading(int row) const;
  // Whether it is one more row of the note over it.
  bool Continues(std::size_t row) const;
  static bool IsRemark(const ListItem& item);
  void Turn(bool right);
  void Choose(const wxString& key, bool through);
  void Forget();
  void DragOn();
  bool Marked(const ListItem& item) const;

  wxColour Theme::* background_;
  std::vector<ListItem> items_;
  Handlers handlers_;
  int selected_ = -1;
  wxPoint menu_place_ = wxDefaultPosition;
  int hover_ = -1;
  // Rows whose name or folder did not fit when they were drawn.
  mutable std::set<std::size_t> cut_;
  // The row a click or drag started on; rows may be replaced meanwhile.
  std::optional<ListItem> pressed_;
  wxPoint pressed_at_;
  bool dragging_ = false;
  // Scrolls and unfolds while something is dragged.
  wxTimer drag_clock_;
  int over_ = -1;
  int over_ticks_ = 0;
  bool several_ = false;
  std::set<wxString> chosen_;
  // Where a choice with Shift begins, and what was selected before a press.
  wxString anchor_;
  wxString before_;
  std::optional<wxString> marked_;
  Glide glide_;
};

}  // namespace mandua::gui
