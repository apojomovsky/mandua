#include "gui/markdown_view.h"

#include <wx/filename.h>
#include <wx/filesys.h>
#include <wx/image.h>
#include <wx/log.h>

#include <algorithm>
#include <optional>

#include "gui/strike.h"
#include "gui/theme.h"
#include "mandua/attachments.h"
#include "mandua/markdown.h"

namespace mandua::gui {
namespace {

namespace fs = std::filesystem;

std::string Hex(const wxColour& colour) {
  return colour.GetAsString(wxC2S_HTML_SYNTAX).ToStdString();
}

// Only pictures really inside the notes, whatever links lead there.
std::optional<markdown::Image> FindImage(const fs::path& root,
                                         const std::string& id,
                                         std::string_view source, int column) {
  const auto path = LinkedFile(root, id, source);
  if (!path) return std::nullopt;
  const wxString name = wxString::FromUTF8(path->string().c_str());
  const wxLogNull quiet;
  wxImage image;
  if (!image.LoadFile(name)) return std::nullopt;
  return markdown::Image{
      wxFileSystem::FileNameToURL(wxFileName(name)).utf8_string(),
      std::min(image.GetWidth(), column)};
}

}  // namespace

MarkdownView::MarkdownView(SmoothView* parent, fs::path root,
                           const Settings& settings)
    : wxHtmlWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                   wxHW_SCROLLBAR_AUTO | wxBORDER_NONE),
      scroller_(parent),
      root_(std::move(root)),
      settings_(settings) {
  m_Parser->AddTagHandler(NewStrikeHandler());
  scroller_->Hold(this,
                  {[] {
                     return wxHTML_SCROLL_STEP;
                   },
                   [this](int height) {
                     const auto* page = GetInternalRepresentation();
                     if (page == nullptr) return 0;
                     // Whole steps, which is how far the page itself can go.
                     const int steps = (page->GetHeight() + GetCharHeight()) /
                                       wxHTML_SCROLL_STEP;
                     return steps * wxHTML_SCROLL_STEP - height;
                   },
                   [this] {
                     return GetViewStart().y;
                   },
                   [this](int step) {
                     Scroll(0, step);
                   }},
                  // Laying a long page out again on every frame would be slow.
                  /*spare=*/3 * wxHTML_SCROLL_STEP);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    // The column is laid out in pixels, so it follows the window.
    CallAfter([this] {
      if (IsShownOnScreen() && Column() != column_) Refill();
    });
  });
}

void MarkdownView::Render(const std::string& id, const std::string& source) {
  const bool same = id == id_;
  id_ = id;
  source_ = source;
  if (!same) shown_.clear();
  Refill();
}

int MarkdownView::Column() const {
  return std::clamp(GetClientSize().GetWidth() - Px(this, 80), Px(this, 120),
                    Px(this, settings_.line_width));
}

void MarkdownView::Refill() {
  column_ = Column();
  const Theme& colours = Colours();
  const double size = UiFont(settings_.font_size).GetFractionalPointSize();
  const double scales[] = {0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.85};
  int sizes[7];
  for (int i = 0; i < 7; ++i) {
    sizes[i] = static_cast<int>(size * scales[i] + 0.5);
  }
  markdown::HtmlStyle style;
  style.background = Hex(colours.surface);
  style.text = Hex(colours.text);
  style.bright = Hex(colours.bright);
  style.muted = Hex(colours.muted);
  style.accent = Hex(colours.accent);
  style.raised = Hex(colours.raised);
  style.border = Hex(colours.border);
  style.code = Hex(colours.code);
  style.width = column_;
  style.image = [this](std::string_view source) {
    return FindImage(root_, id_, source, column_);
  };
  const auto html = markdown::ToHtml(markdown::Parse(source_), style);
  const auto key =
      settings_.editor_font + "\n" + std::to_string(sizes[2]) + "\n" + html;
  if (key == shown_) return;
  const int position = scroller_->Position();
  const bool same = !shown_.empty();
  shown_ = key;
  Freeze();
  SetFonts(wxString::FromUTF8(settings_.editor_font.c_str()), "JetBrains Mono",
           sizes);
  SetBorders(Px(this, 20));
  SetBackgroundColour(colours.surface);
  SetPage(wxString::FromUTF8(html.data(), html.size()));
  scroller_->MoveTo(same ? position : 0);
  Thaw();
}

void MarkdownView::OnLinkClicked(const wxHtmlLinkInfo& link) {
  if (follow_) follow_(link.GetHref().utf8_string());
}

}  // namespace mandua::gui
