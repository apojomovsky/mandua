#include "desktop/strike.h"

#include <wx/dc.h>
#include <wx/html/htmlcell.h>

#include "desktop/page.h"

namespace mandua::gui {
namespace {

// Marks where struck text starts and draws nothing itself.
class StartCell : public wxHtmlCell {};

// Marks where struck text ends and draws the line back to its start.
class EndCell : public wxHtmlCell {
 public:
  EndCell(const StartCell& start, const wxColour& colour, int height, int row)
      : start_(start), colour_(colour), rise_(height * 3 / 10), row_(row) {}

  void Draw(wxDC& dc, int x, int y, int, int, wxHtmlRenderingInfo&) override {
    Strike(dc, x, y);
  }

  void DrawInvisible(wxDC&, int, int, wxHtmlRenderingInfo&) override {}

 private:
  void Strike(wxDC& dc, int x, int y) const {
    dc.SetPen(wxPen(colour_, 1));
    const int width = GetParent()->GetWidth();
    int from = start_.GetPosX();
    // Text that wraps is struck line by line.
    for (int line = start_.GetPosY(); line < GetPosY(); line += row_) {
      dc.DrawLine(x + from, y + line - rise_, x + width, y + line - rise_);
      from = 0;
    }
    const int line = y + GetPosY() - rise_;
    dc.DrawLine(x + from, line, x + GetPosX(), line);
  }

  const StartCell& start_;
  wxColour colour_;
  int rise_;
  // From one line to the next.
  int row_;
};

class StrikeHandler : public wxHtmlWinTagHandler {
 public:
  wxString GetSupportedTags() override { return "DEL"; }

  bool HandleTag(const wxHtmlTag& tag) override {
    auto* start = new StartCell;
    m_WParser->GetContainer()->InsertCell(start);
    const auto* container = m_WParser->GetContainer();
    ParseInner(tag);
    // Inline content only, so it ends in the container where it began.
    if (m_WParser->GetContainer() == container) {
      m_WParser->GetContainer()->InsertCell(new EndCell(
          *start, m_WParser->GetActualColor(), m_WParser->GetCharHeight(),
          static_cast<PageParser*>(m_WParser)->GetRow().Height()));
    }
    return true;
  }
};

}  // namespace

wxHtmlTagHandler* NewStrikeHandler() {
  return new StrikeHandler;
}

}  // namespace mandua::gui
