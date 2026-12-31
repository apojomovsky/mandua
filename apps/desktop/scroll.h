#pragma once

#include <wx/scrolbar.h>
#include <wx/scrolwin.h>
#include <wx/window.h>

#include <functional>

#include "mandua/scroll_motion.h"

#include "desktop/frames.h"

namespace mandua::gui {

/** @brief Scrolls something with the wheel, gliding from step to step. */
class Glide {
 public:
  /** @brief What is scrolled, in pixels. */
  struct Target {
    /** @brief Gets the position. */
    std::function<int()> position;
    /** @brief Gets the largest position. */
    std::function<int()> limit;
    /** @brief Goes to a position within the limit. */
    std::function<void(int)> move;
  };

  /** @brief Starts listening to the wheel.
   * @param window Window that is drawn anew while gliding; must outlive this.
   * @param target What to scroll.
   */
  Glide(wxWindow* window, Target target);

  /** @brief Stops gliding. */
  ~Glide();

  Glide(const Glide&) = delete;
  Glide& operator=(const Glide&) = delete;

  /** @brief Listens to the wheel over another window too.
   * @param window Window that must not outlive this.
   */
  void Listen(wxWindow* window);

  /** @brief Glides by a distance, added to what is left of the last one.
   * @param pixels Distance down, or up if negative.
   */
  void By(double pixels);

  /** @brief Goes on from another position, as what is shown moved.
   * @param pixels Distance down, or up if negative.
   */
  void Shift(int pixels);

  /** @brief Stays where it is. */
  void Stop();

 private:
  void Turn(wxMouseEvent& event);

  wxWindow* window_;
  Target target_;
  ScrollMotion motion_;
  // Part of a pixel that a touchpad moved.
  double rest_ = 0;
  Frames frames_;
};

/** @brief Describes a window that scrolls by single pixels itself.
 * @param window Window with a scroll rate of 1.
 * @param moved Called after it scrolled; may be empty.
 * @return Target for a Glide.
 */
template <typename Window>
Glide::Target ScrolledTarget(Window* window, std::function<void()> moved = {}) {
  return {[window] {
            return window->GetViewStart().y;
          },
          [window] {
            return window->GetVirtualSize().GetHeight() -
                   window->GetClientSize().GetHeight();
          },
          [window, moved = std::move(moved)](int position) {
            window->Scroll(-1, position);
            if (moved) moved();
          }};
}

#ifdef __WXGTK__
using ScrollBar = wxScrollBar;
#else
/** @brief Scroll bar in our colours, like that of GTK, for other systems. */
class ScrollBar : public wxWindow {
 public:
  /** @brief Creates a vertical bar with nothing to scroll.
   * @param parent Owning window, whose colour it has behind.
   */
  explicit ScrollBar(wxWindow* parent);

  /** @brief Says what there is to scroll.
   * @param position Position.
   * @param thumb Visible part.
   * @param range All that there is.
   * @param page How far a click beside the thumb goes.
   */
  void SetScrollbar(int position, int thumb, int range, int page);

  /** @brief Moves the thumb.
   * @param position Position.
   */
  void SetThumbPosition(int position);

  /** @brief Gets the position. @return As given last. */
  [[nodiscard]] int GetThumbPosition() const { return position_; }

  /** @brief Gets the visible part. @return As given last. */
  [[nodiscard]] int GetThumbSize() const { return thumb_; }

  /** @brief Gets all that there is. @return As given last. */
  [[nodiscard]] int GetRange() const { return range_; }

 protected:
  /** @return How wide it is; its length is up to who places it. */
  wxSize DoGetBestClientSize() const override;

 private:
  wxRect Thumb() const;
  void Paint();
  void Press(wxMouseEvent& event);
  void Drag(wxMouseEvent& event);
  void Tell(int position);

  int position_ = 0;
  int thumb_ = 0;
  int range_ = 0;
  int page_ = 0;
  // Where the thumb is held, from its top; -1 if it is not.
  int held_ = -1;
};
#endif

/** @brief Scrolls by pixels a window that can only scroll by larger steps.
 *
 * The window is a little taller than this one and is moved up by what its own
 * scrolling leaves over.
 */
class SmoothView : public wxWindow {
 public:
  /** @brief How to scroll the window inside. */
  struct Steps {
    /** @brief Gets the pixels in a step. */
    std::function<int()> size;
    /** @brief Gets the largest position in pixels, for a visible height. */
    std::function<int(int height)> limit;
    /** @brief Gets how many steps it is scrolled. */
    std::function<int()> position;
    /** @brief Scrolls it to a step, as far as it goes. */
    std::function<void(int)> move;
  };

  /** @brief Creates an empty view.
   * @param parent Owning window.
   */
  explicit SmoothView(wxWindow* parent);

  /** @brief Takes over the scrolling of a window.
   * @param window Child of this view, without a vertical scroll bar.
   * @param steps How to scroll it.
   * @param spare Height always added to the window; if 0, it is only as tall as
   * needed, which resizes it while scrolling.
   */
  void Hold(wxWindow* window, Steps steps, int spare);

  /** @brief Tells whether `Tab` stops here, for the window inside.
   * @return What that window says.
   */
  [[nodiscard]] bool AcceptsFocusFromKeyboard() const override {
    return wxWindow::AcceptsFocusFromKeyboard() && window_ != nullptr &&
           window_->CanAcceptFocusFromKeyboard();
  }

  /** @brief Gets the position.
   * @return Pixels above the visible part.
   */
  [[nodiscard]] int Position() const { return position_; }

  /** @brief Goes to a position at once.
   * @param position Pixels, limited to what there is.
   */
  void MoveTo(int position);

  /** @brief Brings a row into view, a third from the top if it did not show.
   * @param top Pixels from the start to the row.
   * @param height Its height.
   */
  void Reveal(int top, int height);

  /** @brief Follows what is shown, which moved, without ending a glide.
   * @param pixels Distance down, or up if negative.
   */
  void Shift(int pixels);

  /** @brief Adopts how the window inside scrolled or changed by itself. */
  void Follow();

  /** @brief Shows the first step whole if it holds a place.
   * @param y Place in the window inside, in pixels from its top.
   */
  void Uncover(int y);

 private:
  int Limit() const;
  void Place(int position);
  void ScrollBy(wxScrollWinEvent& event);

  wxWindow* window_ = nullptr;
  Steps steps_;
  int spare_ = 0;
  ScrollBar* bar_;
  int position_ = 0;
  // As left by the last move, to notice those of the window itself.
  int step_ = 0;
  int size_ = 0;
  Glide glide_;
};

}  // namespace mandua::gui
