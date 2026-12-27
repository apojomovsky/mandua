#include "desktop/frames.h"

#include <chrono>
#include <utility>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif
#ifdef __WXMSW__
#include <windows.h>
#endif

namespace mandua::gui {

bool Frames::Next(double now) {
  const unsigned tick = tick_;
  // A copy, as it may start another.
  const Step step = step_;
  const bool more = step(now);
  // It may have stopped or started anew, which took care of the rest.
  if (tick_ != tick || more) return true;
  tick_ = 0;
  return false;
}

#ifdef __WXGTK__

Frames::Frames(wxWindow* window) : window_(window) {}

double Frames::Now() {
  return static_cast<double>(g_get_monotonic_time()) / 1000;
}

bool Frames::Wanted() {
  gboolean enabled = TRUE;
  g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &enabled,
               nullptr);
  return enabled != FALSE;
}

void Frames::Start(Step step) {
  step_ = std::move(step);
  if (tick_ != 0) return;
  tick_ = gtk_widget_add_tick_callback(
      static_cast<GtkWidget*>(window_->GetHandle()),
      [](GtkWidget*, GdkFrameClock* clock, gpointer self) -> gboolean {
        const auto now =
            static_cast<double>(gdk_frame_clock_get_frame_time(clock)) / 1000;
        return static_cast<Frames*>(self)->Next(now) ? G_SOURCE_CONTINUE
                                                     : G_SOURCE_REMOVE;
      },
      this, nullptr);
}

void Frames::Stop() {
  if (tick_ == 0) return;
  gtk_widget_remove_tick_callback(static_cast<GtkWidget*>(window_->GetHandle()),
                                  std::exchange(tick_, 0));
}

#else

Frames::Frames(wxWindow* window) : window_(window) {
  timer_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    if (tick_ != 0 && !Next(Now())) timer_.Stop();
  });
}

double Frames::Now() {
  using Clock = std::chrono::steady_clock;
  return std::chrono::duration<double, std::milli>(
             Clock::now().time_since_epoch())
      .count();
}

bool Frames::Wanted() {
#ifdef __WXMSW__
  BOOL enabled = TRUE;
  SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
  return enabled != FALSE;
#else
  return true;
#endif
}

void Frames::Start(Step step) {
  step_ = std::move(step);
  static unsigned last = 0;
  if (tick_ != 0) return;
  tick_ = ++last;
  timer_.Start(10);
}

void Frames::Stop() {
  tick_ = 0;
  timer_.Stop();
}

#endif

Frames::~Frames() {
  Stop();
}

}  // namespace mandua::gui
