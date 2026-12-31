#include "desktop/markdown_view.h"

#include <wx/filename.h>
#include <wx/filesys.h>
#include <wx/image.h>
#include <wx/log.h>

#include <algorithm>
#include <charconv>
#include <functional>
#include <optional>

#include "mandua/attachments.h"
#include "mandua/markdown.h"
#include "mandua/scroll_motion.h"

#include "desktop/diagram_view.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/strike.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

namespace fs = std::filesystem;

// Where diagrams lead when clicked, before their number.
constexpr std::string_view kDiagramLink = "diagram:";

std::string Hex(const wxColour& colour) {
  return colour.GetAsString(wxC2S_HTML_SYNTAX).ToStdString();
}

}  // namespace

wxImage LinkedImage(const fs::path& root, const std::string& id,
                    std::string_view source) {
  // Only pictures really inside the notes, whatever links lead there.
  const auto path = LinkedFile(root, id, source);
  if (!path) return {};
  const wxLogNull quiet;
  wxImage image;
  return image.LoadFile(wxString::FromUTF8(path->string().c_str())) ? image
                                                                    : wxImage();
}

MarkdownView::MarkdownView(SmoothView* parent, fs::path root,
                           const Settings& settings)
    : wxHtmlWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                   wxHW_SCROLLBAR_AUTO | wxBORDER_NONE),
      scroller_(parent),
      root_(std::move(root)),
      settings_(settings) {
  NameIt(this, Tr("Note"));
  delete m_Parser;
  m_Parser = page_ = new PageParser(this);
  m_Parser->SetFS(m_FS);
  // Setting fonts reads the last page anew, so there has to be one.
  SetPage("<html></html>");
  m_Parser->AddTagHandler(NewStrikeHandler());
  m_Parser->AddTagHandler(NewDiagramHandler([this](int number) {
    const auto index = static_cast<std::size_t>(number);
    return index < pictures_.size() ? pictures_[index] : wxBitmap();
  }));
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
      if (IsShownOnScreen() && Column() != column_) Refill(above_);
    });
  });
}

void MarkdownView::Render(const std::string& id, const std::string& source,
                          int above) {
  const bool same = id == id_;
  id_ = id;
  source_ = source;
  if (!same) shown_.clear();
  Refill(above);
}

int MarkdownView::Column() const {
  return std::clamp(GetClientSize().GetWidth() - Px(this, 80), Px(this, 120),
                    Px(this, settings_.line_width));
}

std::vector<std::pair<std::size_t, int>> MarkdownView::Places() const {
  std::vector<std::pair<std::size_t, int>> places{{0, 0}};
  const auto add = [&places](std::size_t byte, int pixel) {
    if (byte > places.back().first && pixel > places.back().second) {
      places.emplace_back(byte, pixel);
    }
  };
  for (const auto& [byte, cell] : page_->Places()) {
    const auto* block = cell->GetParent();
    add(byte,
        block->GetAbsPos().y + block->GetIndent(wxHTML_INDENT_TOP) - above_);
  }
  add(source_.size(),
      GetInternalRepresentation()->GetHeight() - above_ - below_);
  return places;
}

void MarkdownView::Refill(int above) {
  const bool resized = column_ != Column();
  const auto before = Places();
  column_ = Column();
  above_ = above;
  const Theme& colours = Colours();
  const double size = UiFont(settings_.font_size).GetFractionalPointSize();
  const auto points = [](double exact) {
    return static_cast<int>(exact + 0.5);
  };
  const int code =
      points(UiFont(settings_.font_size - 1).GetFractionalPointSize());
  const int title = points(size * kTitleScale);
  const int sizes[7] = {code,
                        code,
                        points(size),
                        points(size * kSectionScale),
                        points(size * kSubtitleScale),
                        title,
                        title};
  const Row row = RowOf(this, settings_);
  wxFont body = UiFont(settings_.font_size);
  body.SetFaceName(wxString::FromUTF8(settings_.editor_font.c_str()));
  markdown::HtmlStyle style;
  style.background = Hex(colours.surface);
  style.text = Hex(colours.text);
  style.bright = Hex(colours.bright);
  style.muted = Hex(colours.muted);
  style.accent = Hex(colours.accent);
  style.link = Hex(colours.link);
  style.raised = Hex(colours.raised);
  style.border = Hex(colours.border);
  style.code = Hex(colours.code);
  style.code_keyword = Hex(colours.code_keyword);
  style.code_string = Hex(colours.code_string);
  style.code_number = Hex(colours.code_number);
  style.width = column_;
  style.above = above_;
  style.below = below_ = 2 * row.Height();
  style.measure = [&](std::string_view text) {
    wxCoord width = 0;
    wxCoord height = 0;
    GetTextExtent(wxString::FromUTF8(text.data(), text.size()), &width, &height,
                  nullptr, nullptr, &body);
    return width;
  };
  style.image =
      [this](std::string_view source) -> std::optional<markdown::Image> {
    const wxImage image = LinkedImage(root_, id_, source);
    if (!image.IsOk()) return std::nullopt;
    const wxFileName name(
        wxString::FromUTF8(LinkedFile(root_, id_, source)->string().c_str()));
    return markdown::Image{wxFileSystem::FileNameToURL(name).utf8_string(),
                           std::min(image.GetWidth(), column_)};
  };
  diagrams_.clear();
  pictures_.clear();
  style.diagram = [this](const std::string& source) {
    markdown::Figure figure;
    const auto number = std::to_string(diagrams_.size());
    const wxBitmap picture =
        DrawDiagram(this, source, settings_.font_size, column_, figure.problem);
    diagrams_.push_back(source);
    pictures_.push_back(picture);
    if (!picture.IsOk()) return figure;
    // The rest tells one page from another when only a diagram changed.
    figure.html = "<div align=\"center\"><a href=\"" +
                  std::string(kDiagramLink) + number + "\"><diagram number=\"" +
                  number + "\" of=\"" +
                  std::to_string(std::hash<std::string>()(source)) + "-" +
                  std::to_string(picture.GetWidth()) + "\"></a></div>";
    return figure;
  };
  auto blocks = markdown::Parse(source_);
  markdown::MarkMissing(blocks, missing_);
  const auto html = markdown::ToHtml(blocks, style);
  const auto key = settings_.editor_font + "\n" + std::to_string(sizes[2]) +
                   "\n" + std::to_string(row.Height()) + "\n" + html;
  if (key == shown_) return;
  const int position = scroller_->Position();
  const bool same = !shown_.empty();
  shown_ = key;
  Freeze();
  page_->SetRow(row);
  SetFonts(wxString::FromUTF8(settings_.editor_font.c_str()), "JetBrains Mono",
           sizes);
  SetBorders(0);
  SetBackgroundColour(colours.surface);
  SetPage(wxString::FromUTF8(html.data(), html.size()));
  if (same && resized) {
    // The same blocks, wrapped at another width.
    std::vector<std::pair<int, int>> moved;
    const auto after = Places();
    for (std::size_t i = 0; i < std::min(before.size(), after.size()); ++i) {
      moved.emplace_back(before[i].second, after[i].second);
    }
    scroller_->MoveTo(Translate(position, moved));
  } else {
    scroller_->MoveTo(same ? position : 0);
  }
  Thaw();
}

void MarkdownView::OnCellMouseHover(wxHtmlCell* cell, wxCoord x, wxCoord y) {
  const auto* link = cell->GetLink(x, y);
  const std::string target =
      link != nullptr ? link->GetHref().utf8_string() : std::string();
  wxString hint;
  if (target.starts_with("wiki:") && missing_.contains(target.substr(5))) {
    hint = Tr("There is no such note yet. Following the link creates it");
  }
  if (hint != GetToolTipText()) SetToolTip(hint);
}

void MarkdownView::OnLinkClicked(const wxHtmlLinkInfo& link) {
  const auto target = link.GetHref().utf8_string();
  if (target.starts_with(kDiagramLink)) {
    std::size_t number = 0;
    std::from_chars(target.data() + kDiagramLink.size(),
                    target.data() + target.size(), number);
    if (number < diagrams_.size()) ShowDiagrams(this, diagrams_, number);
    return;
  }
  if (follow_) follow_(target);
}

}  // namespace mandua::gui
