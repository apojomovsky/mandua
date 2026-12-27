#include "desktop/page.h"

#include <wx/dcclient.h>
#include <wx/html/htmlcell.h>
#include <wx/html/htmlwin.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "desktop/marks.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// The size of titles in HTML.
constexpr int kTitleSize = 6;

// Makes the row it is in as high as the others. It goes after every word, as
// any of them may end up alone in a row.
class StrutCell : public wxHtmlCell {
 public:
  explicit StrutCell(const Row& row) {
    m_Height = row.Height();
    m_Descent = row.descent;
  }

  // Stays with the word before it.
  bool IsLinebreakAllowed() const override { return false; }
};

// Goes before the words of a title, which are larger than their row: it takes
// them as high as the row, and draws them where they stand on its line.
class TitleCell : public wxHtmlCell {
 public:
  explicit TitleCell(const Row& row) : row_(row) {}

  void Add(wxHtmlCell* word) {
    // Only the cell itself may change these.
    int& height = word->*&TitleCell::m_Height;
    int& descent = word->*&TitleCell::m_Descent;
    const int over = height - descent - row_.ascent;
    if (over <= 0) return;
    words_.push_back({word, over});
    height = row_.Height();
    descent = row_.descent;
  }

  void Layout(int width) override {
    // The words get their places anew.
    placed_ = false;
    wxHtmlCell::Layout(width);
  }

  void Draw(wxDC&, int, int, int, int, wxHtmlRenderingInfo&) override {
    if (placed_) return;
    placed_ = true;
    for (const auto& [word, over] : words_) {
      word->SetPos(word->GetPosX(), word->GetPosY() - over);
    }
  }

 private:
  Row row_;
  std::vector<std::pair<wxHtmlCell*, int>> words_;
  bool placed_ = false;
};

// Tells where a part of the note is.
class PlaceCell : public wxHtmlCell {};

class MarkCell : public wxHtmlCell {
 public:
  MarkCell(const wxWindow* window, const wxString& kind, const Row& row,
           int width)
      : window_(window), kind_(kind) {
    m_Width = width;
    m_Height = row.Height();
    m_Descent = row.descent;
  }

  void Layout(int width) override {
    if (kind_ == "rule") m_Width = width;
    wxHtmlCell::Layout(width);
  }

  void Draw(wxDC& dc, int x, int y, int, int, wxHtmlRenderingInfo&) override {
    const std::unique_ptr<wxGraphicsContext> gc(
        wxGraphicsContext::CreateFromUnknownDC(dc));
    if (!gc) return;
    const wxRect box(x + m_PosX, y + m_PosY, m_Width, m_Height);
    if (kind_ == "rule") {
      DrawRule(*gc, window_, box);
    } else if (kind_ == "bullet") {
      DrawBullet(*gc, window_, box);
    } else {
      DrawTask(*gc, window_, box, kind_ == "done");
    }
  }

 private:
  const wxWindow* window_;
  wxString kind_;
};

class PageHandler : public wxHtmlWinTagHandler {
 public:
  PageHandler(PageParser& parser, wxHtmlWindow* window)
      : parser_(parser), window_(window) {}

  wxString GetSupportedTags() override { return "A,P,MARK,PLACE,ROOM"; }

  bool HandleTag(const wxHtmlTag& tag) override {
    const wxString name = tag.GetName();
    if (name == "A") return Link(tag);
    if (name == "P") {
      Open()->SetIndent(parser_.GetRow().Height(), wxHTML_INDENT_TOP);
    } else if (name == "ROOM") {
      int height = 0;
      tag.GetParamAsInt("HEIGHT", &height);
      Open()->SetMinHeight(height);
      m_WParser->CloseContainer();
      m_WParser->OpenContainer();
    } else if (name == "PLACE") {
      unsigned long long at = 0;
      if (!tag.GetParam("AT").ToULongLong(&at)) return false;
      auto* cell = new PlaceCell;
      m_WParser->GetContainer()->InsertCell(cell);
      parser_.AddPlace({static_cast<std::size_t>(at), cell});
    } else {
      const wxString kind = tag.GetParam("KIND");
      wxCoord width = 0;
      wxCoord height = 0;
      m_WParser->GetDC()->SetFont(*m_WParser->CreateCurrentFont());
      m_WParser->GetDC()->GetTextExtent(kind == "bullet" ? "-" : "[ ]", &width,
                                        &height);
      m_WParser->GetContainer()->InsertCell(
          new MarkCell(window_, kind, parser_.GetRow(), width));
    }
    return false;
  }

 private:
  wxHtmlContainerCell* Open() {
    if (m_WParser->GetContainer()->GetFirstChild() != nullptr) {
      m_WParser->CloseContainer();
      m_WParser->OpenContainer();
    }
    return m_WParser->GetContainer();
  }

  // As the viewer does it, but without a line below.
  bool Link(const wxHtmlTag& tag) {
    if (!tag.HasParam("HREF")) return false;
    const wxHtmlLinkInfo link = m_WParser->GetLink();
    const wxColour colour = m_WParser->GetActualColor();
    const auto paint = [this](const wxColour& now) {
      m_WParser->SetActualColor(now);
      m_WParser->GetContainer()->InsertCell(new wxHtmlColourCell(now));
    };
    paint(m_WParser->GetLinkColor());
    m_WParser->SetLink(wxHtmlLinkInfo(tag.GetParam("HREF")));
    ParseInner(tag);
    m_WParser->SetLink(link);
    paint(colour);
    return true;
  }

  PageParser& parser_;
  wxHtmlWindow* window_;
};

}  // namespace

Row RowOf(wxWindow* window, const Settings& settings) {
  // What the editor measures its styles with.
  const wxString sample =
      " `~!@#$%^&*()-_=+\\|[]{};:\"'<,>.?/1234567890"
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
  wxClientDC dc(window);
  Row row;
  const auto fit = [&](const wxFont& font) {
    wxCoord width = 0;
    wxCoord height = 0;
    wxCoord descent = 0;
    dc.GetTextExtent(sample, &width, &height, &descent, nullptr, &font);
    row.ascent = std::max(row.ascent, height - descent);
    row.descent = std::max(row.descent, descent);
  };
  wxFont title = UiFont(settings.font_size);
  title.SetFaceName(wxString::FromUTF8(settings.editor_font.c_str()));
  title.SetFractionalPointSize(title.GetFractionalPointSize() * kRowScale);
  title.SetWeight(wxFONTWEIGHT_BOLD);
  fit(title);
  wxFont code = UiFont(settings.font_size - 1);
  code.SetFaceName("JetBrains Mono");
  fit(code);
  return row;
}

PageParser::PageParser(wxHtmlWindow* window) : wxHtmlWinParser(window) {
  AddTagHandler(new PageHandler(*this, window));
}

void PageParser::InitParser(const wxString& source) {
  places_.clear();
  wxHtmlWinParser::InitParser(source);
}

void PageParser::AddText(const wxString& text) {
  auto* container = GetContainer();
  TitleCell* title = nullptr;
  if (GetFontSize() >= kTitleSize) {
    title = new TitleCell(row_);
    container->InsertCell(title);
  }
  const wxHtmlCell* last = container->GetLastChild();
  wxHtmlWinParser::AddText(text);
  wxHtmlCell* word =
      last != nullptr ? last->GetNext() : container->GetFirstChild();
  while (word != nullptr) {
    wxHtmlCell* next = word->GetNext();
    if (title != nullptr) title->Add(word);
    auto* strut = new StrutCell(row_);
    if (next == nullptr) {
      container->InsertCell(strut);
    } else {
      strut->SetParent(container);
      strut->SetNext(next);
      word->SetNext(strut);
    }
    word = next;
  }
}

}  // namespace mandua::gui
