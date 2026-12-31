#pragma once

#include <wx/graphics.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/textctrl.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mandua/settings.h"
#include "mandua/tasks_view.h"

#include "desktop/masthead.h"
#include "desktop/scroll.h"
#include "desktop/task_card.h"
#include "desktop/welcome_panel.h"

class wxButton;  // NOLINT(readability-identifier-naming)

namespace mandua::gui {

/** @brief Shows tasks, or the home, with a field to add more. */
class BoardPanel : public wxPanel {
 public:
  /** @brief Reactions of the window, which take the index of a row. */
  struct Handlers {
    /** @brief A task was ticked or unticked. */
    std::function<void(std::size_t)> tick;
    /** @brief The date of a task was clicked. */
    std::function<void(std::size_t)> move;
    /** @brief A row was chosen, to see what it is about. */
    std::function<void(std::size_t)> open;
    /** @brief A menu was asked for on a row. */
    std::function<void(std::size_t)> menu;
    /** @brief A task was typed; false if it was not written. */
    std::function<bool(const std::string&)> add;
    /** @brief The next list was asked for, or the one before. */
    std::function<void(int)> step;
    /** @brief A letter was pressed; false if it does nothing. */
    std::function<bool(char)> letter;
    /** @brief A new note was asked for. */
    std::function<void()> new_note;
    /** @brief The last change is to be undone. */
    std::function<void()> undo;
    /** @brief The selected task is to be deleted. */
    std::function<void()> remove;
    /** @brief The user is done here. */
    std::function<void()> leave;
    /** @brief What an open task does. */
    TaskCard::Handlers card;
    /** @brief What the welcome of a new folder does. */
    WelcomePanel::Handlers welcome;
  };

  /** @brief What it shows. */
  struct Content {
    /** @brief Its name, over everything but the home. */
    wxString title;
    /** @brief More about it, after the name; may be empty. */
    wxString more;
    /** @brief Whether it is the home, which has the logo over it, and two
     * columns if they fit. */
    bool home = false;
    /** @brief Whether it welcomes to a new folder, instead of the rows. */
    bool welcome = false;
    /** @brief The rows. */
    std::vector<TaskRow> rows;
    /** @brief Index of the task that is open, if there is any. */
    std::optional<std::size_t> open;
  };

  /** @brief Creates an empty view.
   * @param parent Owning window.
   * @param settings Preferences; must outlive the view.
   * @param handlers Reactions; all must be set.
   */
  BoardPanel(wxWindow* parent, const Settings& settings, Handlers handlers);

  /** @brief Replaces what is shown.
   * @param content What to show.
   * @param stay Whether to stay on the same row, if it is there, rather than
   * going to the first one.
   */
  void Show(Content content, bool stay);
  using wxPanel::Show;

  /** @brief Gets the selected task.
   * @return Index of its row, if there is one.
   */
  [[nodiscard]] std::optional<std::size_t> Current() const;

  /** @brief Gets what shows the open task, under its row. */
  [[nodiscard]] TaskCard& Card() { return *card_; }

  /** @brief Gives the keyboard to the rows. */
  void Focus();

  /** @brief Tells where the menu that was requested goes.
   * @return Place on the screen, below the row; none if it goes at the pointer.
   */
  [[nodiscard]] wxPoint MenuPlace() const { return menu_place_; }

  /** @brief Gives the keyboard to the field for a new task. */
  void FocusField() { add_->SetFocus(); }

  /** @brief Adopts the current theme, zoom and width. */
  void Restyle();

 private:
  /** @brief Parts of a row that do something. */
  enum class Spot { kNone, kTick, kDate, kRow };

  // Whether the logo is large is chosen only when nobody is doing anything.
  void Arrange(bool choose);
  void ShowInWelcome(const wxWindow* button);
  // Places the rows, and tells how high they are.
  int Measure();
  // Where everything begins and how wide it is.
  [[nodiscard]] wxRect Column() const;
  [[nodiscard]] int WhenRight(const wxRect& row) const;
  [[nodiscard]] int RowAt(const wxPoint& point) const;
  [[nodiscard]] Spot SpotAt(const wxPoint& point) const;
  [[nodiscard]] bool Selectable(int row) const;
  void Select(int row);
  void Step(int delta);
  void PlaceCard();
  void ShowCard();
  void Across(int side);
  void HandleKey(wxKeyEvent& event);
  void Click(const wxMouseEvent& event);
  void PaintTop();
  void Paint();
  void DrawRow(wxDC& dc, wxGraphicsContext& gc, int row, const wxRect& area);
  void DrawTaskRow(wxDC& dc, wxGraphicsContext& gc, int row,
                   const wxRect& area);

  const Settings& settings_;
  Handlers handlers_;
  wxTextCtrl* add_;
  wxButton* note_;
  wxScrolledCanvas* list_;
  TaskCard* card_;
  // Scrolls it in a window that is too low.
  wxScrolledWindow* welcome_room_;
  WelcomePanel* welcome_;
  Content content_;
  Masthead masthead_;
  // Where each row is, before scrolling.
  std::vector<wxRect> places_;
  // Where the open task is, before scrolling.
  wxRect card_place_;
  bool columns_ = false;
  wxSize size_;
  int selected_ = -1;
  wxPoint menu_place_ = wxDefaultPosition;
  int hover_ = -1;
  int when_width_ = 0;
  // Whether any task tells which note it is in.
  bool names_ = false;
  std::unique_ptr<Glide> glide_;
};

}  // namespace mandua::gui
