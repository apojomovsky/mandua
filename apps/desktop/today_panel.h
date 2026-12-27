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
#include "mandua/today.h"

#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief Shows what is due, with a field to add more. */
class TodayPanel : public wxPanel {
 public:
  /** @brief Reactions of the window, which take the index of a row. */
  struct Handlers {
    /** @brief A task was ticked or unticked. */
    std::function<void(std::size_t)> tick;
    /** @brief The date of a task was clicked. */
    std::function<void(std::size_t)> move;
    /** @brief A task was chosen, to see it in its note. */
    std::function<void(std::size_t)> open;
    /** @brief The tasks of the next days are to be shown or hidden. */
    std::function<void()> fold;
    /** @brief A task was typed; false if it was not written. */
    std::function<bool(const std::string&)> add;
    /** @brief The last change is to be undone. */
    std::function<void()> undo;
    /** @brief The user is done here. */
    std::function<void()> leave;
  };

  /** @brief Creates an empty view.
   * @param parent Owning window.
   * @param settings Preferences; must outlive the view.
   * @param handlers Reactions; all must be set.
   */
  TodayPanel(wxWindow* parent, const Settings& settings, Handlers handlers);

  /** @brief Replaces the rows, staying on the same task if it is there.
   * @param rows What to show.
   */
  void SetRows(const std::vector<TodayRow>& rows);

  /** @brief Gets the selected task.
   * @return Index of its row, if there is one.
   */
  [[nodiscard]] std::optional<std::size_t> Current() const;

  /** @brief Gives the keyboard to the list. */
  void Focus();

  /** @brief Adopts the current theme, zoom and width. */
  void Restyle();

 private:
  /** @brief Parts of a row that do something. */
  enum class Spot { kNone, kTick, kDate, kRow };

  void Arrange();
  void Measure();
  [[nodiscard]] int RowHeight() const;
  // Where the writing column begins and how wide it is.
  [[nodiscard]] wxRect Column() const;
  [[nodiscard]] int WhenRight() const;
  [[nodiscard]] int RowAt(int y) const;
  [[nodiscard]] Spot SpotAt(const wxPoint& point) const;
  [[nodiscard]] bool Selectable(int row) const;
  void Select(int row);
  void Step(int delta);
  void Activate(int row);
  void HandleKey(wxKeyEvent& event);
  void Paint();
  void DrawRow(wxDC& dc, wxGraphicsContext& gc, int row, int top);

  const Settings& settings_;
  Handlers handlers_;
  wxTextCtrl* add_;
  wxScrolledCanvas* list_;
  std::vector<TodayRow> rows_;
  int selected_ = -1;
  int hover_ = -1;
  int when_width_ = 0;
  std::unique_ptr<Glide> glide_;
};

}  // namespace mandua::gui
