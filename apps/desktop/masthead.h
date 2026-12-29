#pragma once

#include <wx/bitmap.h>
#include <wx/dc.h>
#include <wx/window.h>

namespace mandua::gui {

/** @brief The logo, the name and what the app is, at the top of the home:
 * large and in the middle if there is room, or else in one line. */
class Masthead {
 public:
  /** @brief Creates one in its small form.
   * @param window Where it is drawn; must outlive it.
   */
  explicit Masthead(wxWindow* window) : window_(window) {}

  /** @brief Takes the large form if everything then fits.
   * @param room Height of the window, in pixels.
   * @param below Height of what goes under it.
   */
  void Choose(int room, int below);

  /** @brief Tells how much of the window it takes.
   * @return Its height in pixels.
   */
  [[nodiscard]] int Height() const;

  /** @brief Draws it from the top of the window.
   * @param dc Where to draw.
   * @param column Where the contents of the window begin and end.
   */
  void Draw(wxDC& dc, const wxRect& column);

  /** @brief Forgets the logo, whose colours are those of the theme. */
  void Restyle() { logo_ = wxNullBitmap; }

 private:
  void DrawLogo(wxDC& dc, const wxPoint& at, int side);

  wxWindow* window_;
  bool large_ = false;
  // What is left empty over the large form.
  int above_ = 0;
  // Drawing it from its curves each time would be slow.
  wxBitmap logo_;
};

}  // namespace mandua::gui
