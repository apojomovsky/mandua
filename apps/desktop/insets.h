#pragma once

#include <wx/bitmap.h>
#include <wx/dc.h>
#include <wx/font.h>
#include <wx/stc/stc.h>
#include <wx/timer.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "mandua/live_view.h"

#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief Shows pictures in an editor in place of the lines that describe them.
 *
 * The lines are hidden, except the first, and annotations make room for the
 * picture. Neither is part of the text, so files and undo know nothing of it.
 */
class Insets {
 public:
  /** @brief Draws a picture no wider than a number of pixels.
   *
   * May say what is wrong instead. With neither, the lines are shown.
   */
  using Draw = std::function<wxBitmap(const markdown::Inset& inset, int width,
                                      std::string& problem)>;

  /** @brief How to arrange pictures. */
  struct Layout {
    /** @brief Whether the editor has the keyboard focus. */
    bool focused = false;
    /** @brief Whether a selection that ends on a picture takes all of it. */
    bool extend = false;
    /** @brief Widest picture, in pixels. */
    int width = 0;
  };

  /** @brief Creates it without pictures.
   * @param editor Editor to show them in; must outlive this.
   * @param scroller What scrolls it.
   * @param draw Draws a picture.
   * @param arrange Called when it is time to arrange them again.
   */
  Insets(wxStyledTextCtrl& editor, SmoothView& scroller, Draw draw,
         std::function<void()> arrange);

  /** @brief Sets the look of what is said about pictures.
   * @param style Invisible style, for the room of pictures.
   * @param font Font of the text.
   */
  void SetLook(int style, const wxFont& font);

  /** @brief Takes over what the text describes after it changed.
   * @param insets Pictures of the note, in order.
   */
  void Set(const std::vector<markdown::Inset>& insets);

  /** @brief Forgets all pictures, such as for another note or theme. */
  void Clear();

  /** @brief Shows pictures or lines, depending on the selection.
   * @param layout How to arrange them.
   */
  void Arrange(const Layout& layout);

  /** @brief Paints the pictures over the room made for them.
   * @param dc Where to paint.
   */
  void Paint(wxDC& dc);

  /** @brief Finds the picture at a point.
   * @param point Point of the editor.
   * @return Its position among all, or the number of them if there is none.
   */
  [[nodiscard]] std::size_t At(const wxPoint& point) const;

  /** @brief Finds what the picture at a point shows.
   * @param point Point of the editor.
   * @return Picture, or null if there is none.
   */
  [[nodiscard]] const markdown::Inset* Under(const wxPoint& point) const;

  /** @brief Gets a point of a picture.
   * @param point Point of the editor with a picture under it.
   * @return The point from the top left corner of the picture.
   */
  [[nodiscard]] wxPoint Inside(const wxPoint& point) const;

  /** @brief Gets the pictures.
   * @return What the text describes, in order.
   */
  [[nodiscard]] std::vector<markdown::Inset> All() const;

  /** @brief Finds the picture shown in place of a line.
   * @param line Line of the note.
   * @return Picture, or null if the line is shown.
   */
  [[nodiscard]] const markdown::Inset* Over(int line) const;

 private:
  struct Item {
    markdown::Inset inset;
    // Of the last source that could be drawn.
    wxBitmap picture;
    std::string problem;
    // Whether both are of the current source, and for which width.
    bool settled = false;
    int width = 0;
    // Whether its lines are shown because they are being edited.
    bool open = false;
    int first = 0;
    int last = 0;
    // Rows below its lines, or in place of them.
    int rows = 0;

    // Whether the picture takes the place of the lines.
    [[nodiscard]] bool Rests() const {
      return !open && picture.IsOk() && problem.empty();
    }
    [[nodiscard]] bool Drawn() const {
      return picture.IsOk() || !problem.empty();
    }
  };

  // Whether the selection takes a picture as a whole.
  [[nodiscard]] bool Covered(const Item& item) const;
  void Extend();
  void DrawSome(int width);
  // How far a picture is from being visible, in heights of the view.
  [[nodiscard]] int Distance(const Item& item) const;
  void MakeRoom();
  [[nodiscard]] bool Placed() const;
  [[nodiscard]] wxRect Area(const Item& item) const;
  // Its area without the row that says what is wrong.
  [[nodiscard]] wxRect Room(const Item& item) const;
  [[nodiscard]] static wxPoint Corner(const Item& item, const wxRect& room);

  wxStyledTextCtrl& editor_;
  SmoothView& scroller_;
  Draw draw_;
  std::function<void()> arrange_;
  std::vector<Item> items_;
  // Lines and rows of the last arrangement.
  std::vector<std::vector<int>> placed_;
  int style_ = 0;
  wxFont font_;
  int width_ = 0;
  bool arranging_ = false;
  // Whether the time came to draw what can wait.
  bool due_ = false;
  wxTimer timer_;
};

}  // namespace mandua::gui
