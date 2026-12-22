#pragma once

#include <wx/vscroll.h>

#include <cstddef>
#include <functional>
#include <vector>

namespace mandua::gui {

/** @brief One row of a note list. */
struct ListItem {
  /** @brief What a row stands for. */
  enum class Kind { kNote, kFolder, kCreate };

  /** @brief Kind of row. */
  Kind kind = Kind::kNote;
  /** @brief Note identifier, folder path or name to create. */
  wxString key;
  /** @brief Main text. */
  wxString label;
  /** @brief Secondary text drawn on the right. */
  wxString detail;
  /** @brief Indentation level. */
  int depth = 0;
  /** @brief For folders, whether the contents are shown. */
  bool expanded = true;
};

/** @brief Flat, keyboard and mouse driven list of notes and folders. */
class NoteList : public wxVScrolledWindow {
 public:
  /** @brief Reactions to user input; unset entries are ignored. */
  struct Handlers {
    /** @brief The selection moved by keyboard. */
    std::function<void(const ListItem&)> select;
    /** @brief A row was clicked or Enter pressed. */
    std::function<void(const ListItem&)> activate;
    /** @brief A context menu or deletion was requested for a row. */
    std::function<void(const ListItem&, bool menu)> remove;
  };

  /** @brief Creates an empty list.
   * @param parent Owning window.
   * @param background Background colour.
   */
  NoteList(wxWindow* parent, const wxColour& background);

  /** @brief Sets the input handlers.
   * @param handlers New handlers.
   */
  void SetHandlers(Handlers handlers);

  /** @brief Replaces the rows.
   * @param items New rows.
   * @param selected Key of the note to highlight; may be absent.
   */
  void SetItems(std::vector<ListItem> items, const wxString& selected);

  /** @brief Highlights a note already in the list, without reporting it.
   * @param key Key of the note.
   * @return False if no row holds it, leaving the selection unchanged.
   */
  bool Select(const wxString& key);

  /** @brief Moves the selection and reports it.
   * @param delta Rows to move; clamped to the list.
   */
  void Move(int delta);

  /** @brief Activates the selected row, if any. */
  void Activate();

 private:
  wxCoord OnGetRowHeight(std::size_t row) const override;
  void Paint();
  void DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const;
  void HandleKey(wxKeyEvent& event);
  int RowAt(const wxMouseEvent& event) const;
  bool Selected() const;

  wxColour background_;
  std::vector<ListItem> items_;
  Handlers handlers_;
  int selected_ = -1;
  int hover_ = -1;
};

}  // namespace mandua::gui
