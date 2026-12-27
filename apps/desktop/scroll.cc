#include "desktop/scroll.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// About three lines of text, as is usual for one step of a wheel.
constexpr int kNotch = 80;

#ifndef __WXGTK__

double Now() {
  using Clock = std::chrono::steady_clock;
  return std::chrono::duration<double, std::milli>(
             Clock::now().time_since_epoch())
      .count();
}

bool Animated() {
  return true;
}

void HideBar(wxWindow*) {}

#else

double Now() {
  return static_cast<double>(g_get_monotonic_time()) / 1000;
}

bool Animated() {
  gboolean enabled = TRUE;
  g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &enabled,
               nullptr);
  return enabled != FALSE;
}

// The toolkit shows the bar of a page again whenever that is laid out.
void HideBar(wxWindow* window) {
  auto* widget = static_cast<GtkWidget*>(window->GetHandle());
  if (!GTK_IS_SCROLLED_WINDOW(widget)) return;
  auto* scrolled = GTK_SCROLLED_WINDOW(widget);
  GtkPolicyType across{};
  GtkPolicyType down{};
  gtk_scrolled_window_get_policy(scrolled, &across, &down);
  if (across == GTK_POLICY_EXTERNAL && down == GTK_POLICY_EXTERNAL) return;
  gtk_scrolled_window_set_policy(scrolled, GTK_POLICY_EXTERNAL,
                                 GTK_POLICY_EXTERNAL);
}

#endif

}  // namespace

Glide::Glide(wxWindow* window, Target target)
    : window_(window), target_(std::move(target)) {
  Listen(window);
#ifndef __WXGTK__
  timer_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    if (!Step(Now())) timer_.Stop();
  });
#endif
}

Glide::~Glide() {
  Stop();
}

void Glide::Listen(wxWindow* window) {
  window->Bind(wxEVT_MOUSEWHEEL, &Glide::Turn, this);
}

void Glide::Turn(wxMouseEvent& event) {
  if (event.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL || event.ControlDown()) {
    return event.Skip();
  }
  const int turned = event.GetWheelRotation();
  const double pixels = -static_cast<double>(turned) / event.GetWheelDelta() *
                        Px(window_, kNotch);
  if (turned % event.GetWheelDelta() == 0) return By(pixels);
  // A touchpad, which sends fractions of a step and brings its own momentum.
  Stop();
  rest_ += pixels;
  const int whole = static_cast<int>(rest_);
  rest_ -= whole;
  if (whole != 0) {
    target_.move(std::clamp(target_.position() + whole, 0,
                            std::max(target_.limit(), 0)));
  }
}

void Glide::By(double pixels) {
  const double from = target_.position();
  const double to = std::clamp((tick_ != 0 ? motion_.Target() : from) + pixels,
                               0.0, std::max<double>(target_.limit(), 0));
  rest_ = 0;
  if (!Animated()) return target_.move(static_cast<int>(std::lround(to)));
  motion_.Start(from, to, Now());
  if (tick_ != 0 || from == to) return;
#ifndef __WXGTK__
  tick_ = 1;
  timer_.Start(10);
#else
  // Called once for each frame the screen shows.
  tick_ = gtk_widget_add_tick_callback(
      static_cast<GtkWidget*>(window_->GetHandle()),
      [](GtkWidget*, GdkFrameClock* clock, gpointer self) -> gboolean {
        const auto now =
            static_cast<double>(gdk_frame_clock_get_frame_time(clock)) / 1000;
        return static_cast<Glide*>(self)->Step(now) ? G_SOURCE_CONTINUE
                                                    : G_SOURCE_REMOVE;
      },
      this, nullptr);
#endif
}

bool Glide::Step(double now) {
  const unsigned tick = tick_;
  // The content may have become shorter meanwhile.
  target_.move(std::clamp(static_cast<int>(std::lround(motion_.At(now))), 0,
                          std::max(target_.limit(), 0)));
  // Moving may have stopped it, which removed the callback already.
  if (tick_ != tick) return true;
  if (!motion_.Done(now)) return true;
  tick_ = 0;
  return false;
}

void Glide::Shift(int pixels) {
  const double left = tick_ != 0 ? motion_.Target() - target_.position() : 0;
  target_.move(
      std::clamp(target_.position() + pixels, 0, std::max(target_.limit(), 0)));
  if (tick_ == 0 || pixels == 0) return;
  const double from = target_.position();
  motion_.Start(
      from, std::clamp(from + left, 0.0, std::max<double>(target_.limit(), 0)),
      Now());
}

void Glide::Stop() {
  rest_ = 0;
  if (tick_ == 0) return;
#ifndef __WXGTK__
  tick_ = 0;
  timer_.Stop();
#else
  gtk_widget_remove_tick_callback(static_cast<GtkWidget*>(window_->GetHandle()),
                                  std::exchange(tick_, 0));
#endif
}

SmoothView::SmoothView(wxWindow* parent)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE),
      bar_(new wxScrollBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                           wxSB_VERTICAL)),
      glide_(this, {[this] {
                      return position_;
                    },
                    [this] {
                      return Limit();
                    },
                    [this](int position) {
                      Place(position);
                    }}) {
  bar_->Hide();
  Bind(wxEVT_SIZE, [this](wxSizeEvent&) {
    Place(position_);
  });
  for (const auto& type :
       {wxEVT_SCROLL_TOP, wxEVT_SCROLL_BOTTOM, wxEVT_SCROLL_LINEUP,
        wxEVT_SCROLL_LINEDOWN, wxEVT_SCROLL_PAGEUP, wxEVT_SCROLL_PAGEDOWN,
        wxEVT_SCROLL_THUMBTRACK, wxEVT_SCROLL_THUMBRELEASE}) {
    bar_->Bind(type, [this](wxScrollEvent& event) {
      MoveTo(event.GetPosition());
    });
  }
  glide_.Listen(bar_);
}

void SmoothView::Hold(wxWindow* window, Steps steps, int spare) {
  window_ = window;
  steps_ = std::move(steps);
  spare_ = spare;
  glide_.Listen(window);
  for (const auto& type : {wxEVT_SCROLLWIN_TOP, wxEVT_SCROLLWIN_BOTTOM,
                           wxEVT_SCROLLWIN_LINEUP, wxEVT_SCROLLWIN_LINEDOWN,
                           wxEVT_SCROLLWIN_PAGEUP, wxEVT_SCROLLWIN_PAGEDOWN}) {
    window->Bind(type, &SmoothView::ScrollBy, this);
  }
}

void SmoothView::ScrollBy(wxScrollWinEvent& event) {
  if (event.GetOrientation() != wxVERTICAL) return event.Skip();
  const auto type = event.GetEventType();
  // A little of the last page stays to go on reading from.
  const int page = std::max(GetClientSize().GetHeight() - Px(this, 40), 1);
  glide_.By(type == wxEVT_SCROLLWIN_TOP        ? -Limit()
            : type == wxEVT_SCROLLWIN_BOTTOM   ? Limit()
            : type == wxEVT_SCROLLWIN_LINEUP   ? -Px(this, kNotch / 2)
            : type == wxEVT_SCROLLWIN_LINEDOWN ? Px(this, kNotch / 2)
            : type == wxEVT_SCROLLWIN_PAGEUP   ? -page
                                               : page);
}

int SmoothView::Limit() const {
  if (window_ == nullptr) return 0;
  return std::max(steps_.limit(GetClientSize().GetHeight()), 0);
}

void SmoothView::MoveTo(int position) {
  glide_.Stop();
  Place(position);
}

void SmoothView::Shift(int pixels) {
  // The window inside may have scrolled by itself too.
  glide_.Shift(pixels + (steps_.position() - step_) * size_);
}

void SmoothView::Follow() {
  if (steps_.position() != step_ || steps_.size() != size_) {
    MoveTo(steps_.position() * steps_.size());
  } else {
    // The end may have moved.
    Place(position_);
  }
}

void SmoothView::Uncover(int y) {
  const int top = step_ * size_;
  if (y >= 0 && y < position_ - top) MoveTo(top);
}

void SmoothView::Place(int position) {
  if (window_ == nullptr) return;
  const wxSize area = GetClientSize();
  if (area.GetHeight() <= 0) return;
  const int limit = Limit();
  position_ = std::clamp(position, 0, limit);
  size_ = std::max(steps_.size(), 1);
  const int wanted = position_ / size_;
  if (steps_.position() != wanted) steps_.move(wanted);
  step_ = steps_.position();
  const int over = position_ - step_ * size_;
  const bool barred = limit > 0;
  const int bar = barred ? bar_->GetBestSize().GetWidth() : 0;
  const wxRect room(0, -over, area.GetWidth() - bar,
                    area.GetHeight() + (spare_ > 0 ? spare_ : over));
  if (window_->GetRect() != room) window_->SetSize(room);
  HideBar(window_);
  if (bar_->IsShown() != barred) bar_->Show(barred);
  if (!barred) return;
  const wxRect side(area.GetWidth() - bar, 0, bar, area.GetHeight());
  if (bar_->GetRect() != side) bar_->SetSize(side);
  if (bar_->GetRange() != limit + area.GetHeight() ||
      bar_->GetThumbSize() != area.GetHeight()) {
    bar_->SetScrollbar(position_, area.GetHeight(), limit + area.GetHeight(),
                       area.GetHeight());
  } else if (bar_->GetThumbPosition() != position_) {
    bar_->SetThumbPosition(position_);
  }
}

}  // namespace mandua::gui
