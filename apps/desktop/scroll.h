#pragma once

#include <wx/scrolbar.h>
#include <wx/scrolwin.h>
#include <wx/timer.h>
#include <wx/window.h>

#include <functional>

#include "mandua/scroll_motion.h"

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
  // Moves on; false once there.
  bool Step(double now);

  wxWindow* window_;
  Target target_;
  ScrollMotion motion_;
  // Part of a pixel that a touchpad moved.
  double rest_ = 0;
  // Not 0 while gliding.
  unsigned tick_ = 0;
#ifndef __WXGTK__
  wxTimer timer_;
#endif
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

  /** @brief Gets the position.
   * @return Pixels above the visible part.
   */
  [[nodiscard]] int Position() const { return position_; }

  /** @brief Goes to a position at once.
   * @param position Pixels, limited to what there is.
   */
  void MoveTo(int position);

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
  wxScrollBar* bar_;
  int position_ = 0;
  // As left by the last move, to notice those of the window itself.
  int step_ = 0;
  int size_ = 0;
  Glide glide_;
};

}  // namespace mandua::gui
