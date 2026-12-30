#include "desktop/diagram_view.h"

#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/display.h>
#include <wx/html/htmlcell.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/mstream.h>
#include <wx/sizer.h>
#include <wx/stdpaths.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

#include "desktop/language.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

// Size of the text of a diagram, in its own units.
constexpr double kUnits = 16;
constexpr double kPixelsPerPoint = 96.0 / 72;

wxBitmap Decode(const std::string& png, double scale) {
  if (png.empty()) return {};
  const wxLogNull quiet;
  wxMemoryInputStream input(png.data(), png.size());
  wxImage image;
  return image.LoadFile(input, wxBITMAP_TYPE_PNG)
             ? wxBitmap(image, wxBITMAP_SCREEN_DEPTH, scale)
             : wxBitmap();
}

class DiagramCell : public wxHtmlCell {
 public:
  explicit DiagramCell(const wxBitmap& bitmap) : bitmap_(bitmap) {
    m_Width = static_cast<int>(std::ceil(bitmap.GetScaledWidth()));
    m_Height = static_cast<int>(std::ceil(bitmap.GetScaledHeight()));
  }

  void Draw(wxDC& dc, int x, int y, int, int, wxHtmlRenderingInfo&) override {
    dc.DrawBitmap(bitmap_, x + m_PosX, y + m_PosY, /*useMask=*/true);
  }

 private:
  wxBitmap bitmap_;
};

class DiagramHandler : public wxHtmlWinTagHandler {
 public:
  explicit DiagramHandler(std::function<wxBitmap(int)> find)
      : find_(std::move(find)) {}

  wxString GetSupportedTags() override { return "DIAGRAM"; }

  bool HandleTag(const wxHtmlTag& tag) override {
    int number = 0;
    if (!tag.GetParamAsInt("NUMBER", &number)) return false;
    const wxBitmap bitmap = find_(number);
    if (!bitmap.IsOk()) return false;
    auto* cell = new DiagramCell(bitmap);
    cell->SetLink(m_WParser->GetLink());
    m_WParser->GetContainer()->InsertCell(cell);
    return false;
  }

 private:
  std::function<wxBitmap(int)> find_;
};

// One diagram at a time, which the wheel zooms and dragging moves.
class DiagramCanvas final : public wxWindow {
 public:
  DiagramCanvas(wxDialog* dialog, std::vector<std::string> sources,
                std::size_t first)
      : wxWindow(dialog, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxBORDER_NONE | wxWANTS_CHARS),
        dialog_(dialog),
        sources_(std::move(sources)),
        current_(std::min(first, sources_.size() - 1)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCursor(wxCursor(wxCURSOR_SIZING));
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      Paint();
    });
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
      event.Skip();
      if (fitted_) FitWhole();
      Refresh();
    });
    Bind(wxEVT_KEY_DOWN, &DiagramCanvas::Key, this);
    Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& event) {
      if (event.GetWheelDelta() == 0) return;
      const double notches =
          static_cast<double>(event.GetWheelRotation()) / event.GetWheelDelta();
      Zoom(std::pow(kStep, notches), event.GetPosition());
    });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
      held_ = event.GetPosition();
      if (!HasCapture()) CaptureMouse();
    });
    // It is let go where it ends, as the last moves may not have been told.
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
      if (!HasCapture()) return;
      ReleaseMouse();
      DragTo(event.GetPosition());
    });
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [](wxMouseCaptureLostEvent&) {});
    Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
      if (HasCapture()) DragTo(event.GetPosition());
    });
    Turn(current_);
  }

 private:
  static constexpr double kStep = 1.2;

  void DragTo(wxPoint position) {
    const wxPoint moved = position - held_;
    held_ = position;
    if (moved != wxPoint()) Move(moved.x, moved.y);
  }

  void Turn(std::size_t which) {
    current_ = which;
    dialog_->SetTitle(sources_.size() > 1 ? Tr("Diagram {0} of {1}",
                                               current_ + 1, sources_.size())
                                          : Tr("Diagram"));
    zoom_ = 1;
    Draw();
    natural_ = picture_.IsOk() ? picture_.GetScaledSize() : wxSize();
    FitWhole();
    Refresh();
  }

  // Shows it whole, but no larger than twice its size.
  void FitWhole() {
    fitted_ = true;
    if (natural_.x < 1 || natural_.y < 1) return;
    const wxSize place = GetClientSize() - wxSize(Px(this, 48), Px(this, 48));
    zoom_ = std::clamp(std::min(static_cast<double>(place.x) / natural_.x,
                                static_cast<double>(place.y) / natural_.y),
                       kSmallest, 2.0);
    Draw();
    offset_ = {};
  }

  void Draw() {
    const double size = kSize * zoom_;
    std::string problem;
    wxBitmap drawn = DrawDiagram(this, sources_[current_], size, 0, problem);
    // Some are too large to draw at every size.
    if (drawn.IsOk() || !picture_.IsOk() || zoom_ <= 1) {
      picture_ = drawn;
      problem_ = wxString::FromUTF8(problem.c_str());
    }
  }

  void Zoom(double by, const wxPoint& around) {
    const double before = zoom_;
    zoom_ = std::clamp(zoom_ * by, kSmallest, kLargest);
    if (zoom_ == before) return;
    const wxSize size = GetClientSize();
    const wxPoint middle(size.x / 2, size.y / 2);
    const wxSize old = picture_.IsOk() ? picture_.GetScaledSize() : wxSize();
    Draw();
    if (!picture_.IsOk()) return;
    if (picture_.GetScaledSize() == old) {
      zoom_ = before;
      return;
    }
    // What is under the pointer stays there.
    const wxPoint from = around - middle;
    const double ratio = zoom_ / before;
    offset_.x = from.x - (from.x - offset_.x) * ratio;
    offset_.y = from.y - (from.y - offset_.y) * ratio;
    fitted_ = false;
    Move(0, 0);
  }

  // Keeps at least a part of the diagram in sight.
  void Move(int x, int y) {
    const wxSize size = GetClientSize();
    const wxSize drawn = picture_.IsOk() ? picture_.GetScaledSize() : wxSize();
    const double most_x = std::max(0, drawn.x - size.x) / 2.0 + Px(this, 48);
    const double most_y = std::max(0, drawn.y - size.y) / 2.0 + Px(this, 48);
    offset_.x = std::clamp(offset_.x + x, -most_x, most_x);
    offset_.y = std::clamp(offset_.y + y, -most_y, most_y);
    Refresh();
  }

  void Key(wxKeyEvent& event) {
    const wxSize size = GetClientSize();
    const wxPoint middle(size.x / 2, size.y / 2);
    const int step = Px(this, 60);
    const std::size_t count = sources_.size();
    switch (event.GetKeyCode()) {
      case WXK_ESCAPE:
        dialog_->EndModal(wxID_CANCEL);
        return;
      case WXK_LEFT:
        return Move(step, 0);
      case WXK_RIGHT:
        return Move(-step, 0);
      case WXK_UP:
        return Move(0, step);
      case WXK_DOWN:
        return Move(0, -step);
      case '+':
      case '=':
      case WXK_NUMPAD_ADD:
        return Zoom(kStep, middle);
      case '-':
      case WXK_NUMPAD_SUBTRACT:
        return Zoom(1 / kStep, middle);
      case '0':
      case WXK_NUMPAD0:
        FitWhole();
        Refresh();
        return;
      case WXK_TAB:
        if (count < 2) return;
        return Turn((current_ + (event.ShiftDown() ? count - 1 : 1)) % count);
      default:
        event.Skip();
    }
  }

  void Paint() {
    wxAutoBufferedPaintDC dc(this);
    UseScaleOf(dc, this);
    const Theme& colours = Colours();
    dc.SetBackground(colours.surface);
    dc.Clear();
    const wxSize size = GetClientSize();
    dc.SetFont(UiFont(10));
    dc.SetTextForeground(colours.muted);
    if (!picture_.IsOk()) {
      dc.DrawLabel(problem_, wxRect(size), wxALIGN_CENTER);
      return;
    }
    const wxSize drawn = picture_.GetScaledSize();
    dc.DrawBitmap(picture_,
                  static_cast<int>((size.x - drawn.x) / 2.0 + offset_.x),
                  static_cast<int>((size.y - drawn.y) / 2.0 + offset_.y),
                  /*useMask=*/true);
    const auto keys =
        sources_.size() > 1
            ? Tr("Wheel or + - to zoom, drag to move, 0 to fit, Tab for the "
                 "next")
            : Tr("Wheel or + - to zoom, drag to move, 0 to fit");
    dc.DrawLabel(keys, wxRect(size).Deflate(Px(this, 12)),
                 wxALIGN_BOTTOM | wxALIGN_CENTER_HORIZONTAL);
  }

  static constexpr double kSize = 12;
  static constexpr double kSmallest = 0.05;
  static constexpr double kLargest = 8;

  wxDialog* dialog_;
  std::vector<std::string> sources_;
  std::size_t current_;
  wxBitmap picture_;
  wxString problem_;
  wxSize natural_;
  double zoom_ = 1;
  // Whether it follows the size of the window.
  bool fitted_ = true;
  // From the middle of the window to that of the diagram.
  wxRealPoint offset_;
  wxPoint held_;
};

}  // namespace

Diagrams& SharedDiagrams() {
  // Never destroyed: the thread that reads the fonts may still hold it
  // when the app is closing.
  static Diagrams* shared = new Diagrams([] {
    std::vector<std::filesystem::path> fonts;
    const std::filesystem::path program(
        wxStandardPaths::Get().GetExecutablePath().utf8_string());
    for (const char* style : {"Regular", "Italic", "Bold", "BoldItalic"}) {
      const auto font = program.parent_path() / "fonts" /
                        ("Inter-" + std::string(style) + ".otf");
      std::error_code ignored;
      if (std::filesystem::is_regular_file(font, ignored)) {
        fonts.push_back(font);
      }
    }
    return fonts;
  }());
  return *shared;
}

void WarmDiagrams() {
  static std::once_flag warmed;
  std::call_once(warmed, [] {
    std::thread([] {
      SharedDiagrams().Prepare();
    }).detach();
  });
}

wxBitmap DrawDiagram(const wxWindow* window, const std::string& source,
                     double size, int width, std::string& problem) {
  const double density = window->GetContentScaleFactor();
  const Theme& colours = Colours();
  PictureLook look;
  look.dark = colours.surface.GetLuminance() < 0.5;
  look.scale =
      size * kPixelsPerPoint / kUnits * Px(window, 100) / 100 * density;
  look.width = static_cast<int>(width * density);
  const auto hex = [](const wxColour& colour) {
    return colour.GetAsString(wxC2S_HTML_SYNTAX).utf8_string();
  };
  look.colours = {hex(colours.surface), hex(colours.raised),
                  hex(colours.accent), hex(colours.muted), hex(colours.text)};
  const auto drawing = SharedDiagrams().Picture(source, look);
  problem = drawing->problem;
  return Decode(drawing->content, density);
}

wxHtmlTagHandler* NewDiagramHandler(std::function<wxBitmap(int)> find) {
  return new DiagramHandler(std::move(find));
}

void ShowDiagrams(wxWindow* parent, std::vector<std::string> sources,
                  std::size_t first) {
  wxWindow* window = wxGetTopLevelParent(parent);
  wxDialog dialog(window, wxID_ANY, Tr("Diagram"), wxDefaultPosition,
                  wxDefaultSize,
                  wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX);
  MatchTitleBar(&dialog);
  const wxRect screen =
      wxDisplay(std::max(0, wxDisplay::GetFromWindow(window))).GetClientArea();
  dialog.SetSize(screen.GetWidth() * 4 / 5, screen.GetHeight() * 4 / 5);
  auto* canvas = new DiagramCanvas(&dialog, std::move(sources), first);
  auto* place = new wxBoxSizer(wxVERTICAL);
  place->Add(canvas, 1, wxEXPAND);
  dialog.SetSizer(place);
  dialog.CentreOnParent();
  canvas->SetFocus();
  dialog.ShowModal();
}

}  // namespace mandua::gui
