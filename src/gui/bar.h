#pragma once

#include <wx/panel.h>

#include <functional>

namespace mandua::gui {

/** @brief Flat strip with a text on each side, used for headers and status. */
class Bar : public wxPanel {
 public:
  /** @brief Visual parameters of a bar. */
  struct Style {
    /** @brief Background colour. */
    wxColour background;
    /** @brief Font of both texts. */
    wxFont font;
    /** @brief Height in device-independent pixels. */
    int height;
  };

  /** @brief Creates an empty bar.
   * @param parent Owning window.
   * @param style Visual parameters.
   */
  Bar(wxWindow* parent, const Style& style);

  /** @brief Replaces the left text.
   * @param text New text.
   * @param colour Text colour.
   */
  void SetLeft(const wxString& text, const wxColour& colour);

  /** @brief Replaces the right text.
   * @param text New text.
   * @param colour Text colour.
   */
  void SetRight(const wxString& text, const wxColour& colour);

  /** @brief Makes the right text clickable.
   * @param action Called on click.
   */
  void OnRightClick(std::function<void()> action);

 private:
  void Paint();

  wxColour background_;
  wxString left_;
  wxString right_;
  wxColour left_colour_;
  wxColour right_colour_;
  std::function<void()> action_;
};

}  // namespace mandua::gui
