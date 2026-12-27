#pragma once

#include <wx/timer.h>
#include <wx/window.h>

#include <functional>

namespace mandua::gui {

/** @brief Calls something once for each frame that the screen shows. */
class Frames {
 public:
  /** @brief Draws the next frame; receives the time in milliseconds, and
   * returns false after the last one. */
  using Step = std::function<bool(double now)>;

  /** @brief Creates a clock that stands still.
   * @param window Window that is drawn anew; must outlive this.
   */
  explicit Frames(wxWindow* window);

  /** @brief Stops. */
  ~Frames();

  Frames(const Frames&) = delete;
  Frames& operator=(const Frames&) = delete;

  /** @brief Starts, or goes on with another step if it was running.
   * @param step What to call.
   */
  void Start(Step step);

  /** @brief Stops, also from within a step. */
  void Stop();

  /** @brief Tells whether there are more frames to come.
   * @return True from Start until the last step.
   */
  [[nodiscard]] bool Running() const { return tick_ != 0; }

  /** @brief Gets the time that steps are given.
   * @return Milliseconds since some moment.
   */
  [[nodiscard]] static double Now();

  /** @brief Tells whether the user wants to see things move.
   * @return False if the desktop has its animations turned off.
   */
  [[nodiscard]] static bool Wanted();

 private:
  bool Next(double now);

  wxWindow* window_;
  Step step_;
  // Not 0 while running.
  unsigned tick_ = 0;
#ifndef __WXGTK__
  wxTimer timer_;
#endif
};

}  // namespace mandua::gui
