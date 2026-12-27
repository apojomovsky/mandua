#pragma once

#include <wx/graphics.h>
#include <wx/window.h>

#include <functional>
#include <vector>

#include "mandua/format.h"

namespace mandua::gui {

/** @brief Quiet row of formatting buttons above a note. */
class FormatBar : public wxWindow {
 public:
  /** @brief Creates the row.
   * @param parent Owning window.
   * @param apply Receives the chosen format.
   * @param set_date Asks for the date of a task.
   */
  FormatBar(wxWindow* parent, std::function<void(markdown::Format)> apply,
            std::function<void()> set_date);

  /** @brief Shows or hides the buttons, keeping the room they take.
   * @param active Whether the note is the focused one.
   */
  void SetActive(bool active);

  /** @brief Sets the text style to show.
   * @param style Style of the line with the cursor.
   */
  void SetTextStyle(markdown::Format style);

  /** @brief Sets where the first button starts.
   * @param margin Distance from the left, in pixels.
   */
  void SetIndent(int margin);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

  /** @brief Keeps the keyboard in the note.
   * @return False.
   */
  bool AcceptsFocus() const override { return false; }

 private:
  // A button; without a tooltip, a gap between groups.
  struct Button {
    markdown::Format format;
    const char* tip;
    bool date = false;
  };

  static const std::vector<Button>& Buttons();
  [[nodiscard]] int Start() const;
  [[nodiscard]] wxRect Area(std::size_t index) const;
  [[nodiscard]] int At(const wxPoint& point) const;
  void Paint();
  void DrawIcon(wxGraphicsContext& gc, const Button& button, const wxRect& area,
                const wxColour& colour);
  void ChooseStyle();

  std::function<void(markdown::Format)> apply_;
  std::function<void()> set_date_;
  bool active_ = true;
  markdown::Format style_ = markdown::Format::kText;
  int indent_ = 0;
  int hovered_ = -1;
};

}  // namespace mandua::gui
