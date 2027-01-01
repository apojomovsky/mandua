#pragma once

#include <wx/graphics.h>
#include <wx/panel.h>

#include "mandua/sketch.h"

#include "desktop/theme.h"

namespace mandua::gui {

/** @brief Shows one of the drawings of connecting devices.
 *
 * It is as large as the zoom and the screen ask, in the colours of the theme,
 * and smaller or larger if its sizer says so, always in proportion.
 */
class SketchPanel : public wxPanel {
 public:
  /** @brief Creates it with a drawing.
   * @param parent Owning window.
   * @param sketch What to draw.
   * @param ground Which colour of the theme is behind it: that of dialogs
   * unless another is given.
   */
  SketchPanel(wxWindow* parent, Sketch sketch,
              wxColour Theme::* ground = &Theme::popup);

  /** @brief Changes the drawing, also for who hears the screen.
   * @param sketch What to draw.
   */
  void SetSketch(Sketch sketch);

  /** @brief Takes the zoom and colours in use, after ApplyTheme. */
  void Restyle();

  /** @brief Keeps the keyboard out, as there is nothing to do here.
   * @return False.
   */
  [[nodiscard]] bool AcceptsFocus() const override { return false; }

 protected:
  /** @brief Gets the size that it has unless it is given another.
   * @return Size in pixels.
   */
  [[nodiscard]] wxSize DoGetBestClientSize() const override;

 private:
  void Paint();
  void DrawShape(wxGraphicsContext& gc, const SketchShape& shape, double left,
                 double top, double scale) const;
  const wxColour& ColourOf(Ink ink) const;

  Sketch sketch_;
  wxColour Theme::* ground_;
};

}  // namespace mandua::gui
