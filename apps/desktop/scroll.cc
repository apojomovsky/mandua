#include "desktop/scroll.h"

#include <wx/dcbuffer.h>

#include <algorithm>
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

// The toolkit shows the bar of a page again whenever that is laid out.
void HideBar(wxWindow* window) {
#ifdef __WXGTK__
  auto* widget = static_cast<GtkWidget*>(window->GetHandle());
  if (!GTK_IS_SCROLLED_WINDOW(widget)) return;
  auto* scrolled = GTK_SCROLLED_WINDOW(widget);
  GtkPolicyType across{};
  GtkPolicyType down{};
  gtk_scrolled_window_get_policy(scrolled, &across, &down);
  if (across == GTK_POLICY_EXTERNAL && down == GTK_POLICY_EXTERNAL) return;
  gtk_scrolled_window_set_policy(scrolled, GTK_POLICY_EXTERNAL,
                                 GTK_POLICY_EXTERNAL);
#else
  static_cast<void>(window);
#endif
}

}  // namespace

Glide::Glide(wxWindow* window, Target target)
    : window_(window), target_(std::move(target)), frames_(window) {
  Listen(window);
}

Glide::~Glide() = default;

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
  const double to =
      std::clamp((frames_.Running() ? motion_.Target() : from) + pixels, 0.0,
                 std::max<double>(target_.limit(), 0));
  rest_ = 0;
  if (!Frames::Wanted()) return target_.move(static_cast<int>(std::lround(to)));
  motion_.Start(from, to, Frames::Now());
  if (frames_.Running() || from == to) return;
  frames_.Start([this](double now) {
    // The content may have become shorter meanwhile.
    target_.move(std::clamp(static_cast<int>(std::lround(motion_.At(now))), 0,
                            std::max(target_.limit(), 0)));
    return !motion_.Done(now);
  });
}

void Glide::Shift(int pixels) {
  const double left =
      frames_.Running() ? motion_.Target() - target_.position() : 0;
  target_.move(
      std::clamp(target_.position() + pixels, 0, std::max(target_.limit(), 0)));
  if (!frames_.Running() || pixels == 0) return;
  const double from = target_.position();
  motion_.Start(
      from, std::clamp(from + left, 0.0, std::max<double>(target_.limit(), 0)),
      Frames::Now());
}

void Glide::Stop() {
  rest_ = 0;
  frames_.Stop();
}

#ifndef __WXGTK__
namespace {

int Scaled(int value, int by, int over) {
  return static_cast<int>(std::lround(static_cast<double>(value) * by / over));
}

}  // namespace

ScrollBar::ScrollBar(wxWindow* parent) : wxWindow(parent, wxID_ANY) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_LEFT_DOWN, &ScrollBar::Press, this);
  Bind(wxEVT_LEFT_DCLICK, &ScrollBar::Press, this);
  Bind(wxEVT_MOTION, &ScrollBar::Drag, this);
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) {
    held_ = -1;
    if (HasCapture()) ReleaseMouse();
  });
  Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
    held_ = -1;
  });
}

wxSize ScrollBar::DoGetBestClientSize() const {
  return {Px(this, 10), -1};
}

void ScrollBar::SetScrollbar(int position, int thumb, int range, int page) {
  position_ = position;
  thumb_ = thumb;
  range_ = range;
  page_ = page;
  Refresh();
}

void ScrollBar::SetThumbPosition(int position) {
  position_ = position;
  Refresh();
}

wxRect ScrollBar::Thumb() const {
  const wxSize size = GetClientSize();
  if (range_ <= thumb_) return {};
  const int height =
      std::min(std::max(Px(this, 40), Scaled(size.y, thumb_, range_)), size.y);
  const int top = Scaled(size.y - height, position_, range_ - thumb_);
  return {0, top, size.x, height};
}

void ScrollBar::Paint() {
  wxAutoBufferedPaintDC dc(this);
  UseScaleOf(dc, this);
  dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
  dc.Clear();
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(Colours().thumb));
  dc.DrawRoundedRectangle(Thumb().Deflate(Px(this, 2)), Px(this, 3));
}

void ScrollBar::Press(wxMouseEvent& event) {
  const wxRect thumb = Thumb();
  const int y = event.GetY();
  if (y < thumb.y) return Tell(position_ - page_);
  if (y >= thumb.y + thumb.height) return Tell(position_ + page_);
  held_ = y - thumb.y;
  CaptureMouse();
}

void ScrollBar::Drag(wxMouseEvent& event) {
  const int room = GetClientSize().y - Thumb().height;
  if (held_ < 0 || room <= 0) return;
  Tell(Scaled(event.GetY() - held_, range_ - thumb_, room));
}

void ScrollBar::Tell(int position) {
  wxScrollEvent event(wxEVT_SCROLL_THUMBTRACK, GetId(),
                      std::clamp(position, 0, std::max(range_ - thumb_, 0)),
                      wxVERTICAL);
  event.SetEventObject(this);
  ProcessWindowEvent(event);
}
#endif

SmoothView::SmoothView(wxWindow* parent)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE | wxTAB_TRAVERSAL),
#ifdef __WXGTK__
      bar_(new ScrollBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                         wxSB_VERTICAL)),
#else
      bar_(new ScrollBar(this)),
#endif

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
  Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent&) {
    if (window_ != nullptr) window_->SetFocus();
  });
#ifdef __WXGTK__
  // GTK moves the focus by itself, and would stop here besides in the window
  // inside.
  SetCanFocus(false);
#else
  // Tab in the window inside goes on from here, or it would come back to it.
  Bind(wxEVT_NAVIGATION_KEY, [this](wxNavigationKeyEvent& event) {
    // From the parent, which looks for where to go.
    if (event.GetEventObject() == GetParent()) return event.Skip();
    event.SetCurrentFocus(this);
    if (!GetParent()->HandleWindowEvent(event)) event.Skip();
  });
#endif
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

void SmoothView::Reveal(int top, int height) {
  const int room = GetClientSize().GetHeight();
  const int above = top - position_;
  if (above < 0 || above + height > room) MoveTo(top - room / 3);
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
