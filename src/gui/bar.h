#pragma once

#include <wx/panel.h>

#include <functional>

#include "gui/theme.h"

namespace mandua::gui {

/** @brief Flat strip with a text on each side, used for headers and status. */
class Bar : public wxPanel {
 public:
  /** @brief Visual parameters of a bar. */
  struct Style {
    /** @brief Theme colour of the background. */
    wxColour Theme::* background;
    /** @brief Font size of both texts at normal zoom. */
    double points;
    /** @brief Weight of both texts. */
    wxFontWeight weight;
    /** @brief Height in device-independent pixels at normal zoom. */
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

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

 private:
  void Paint();

  Style style_;
  wxString left_;
  wxString right_;
  wxColour left_colour_;
  wxColour right_colour_;
  std::function<void()> action_;
};

}  // namespace mandua::gui
