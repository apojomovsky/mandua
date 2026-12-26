#include "desktop/strike.h"

#include <wx/dc.h>
#include <wx/html/htmlcell.h>

#include <utility>

#include "desktop/marks.h"
#include "desktop/page.h"

namespace mandua::gui {
namespace {

// Marks where struck text starts and draws nothing itself.
class StartCell : public wxHtmlCell {};

// Marks where struck text ends and draws the line back to its start.
class EndCell : public wxHtmlCell {
 public:
  EndCell(const StartCell& start, const wxColour& colour, wxFont font, int row)
      : start_(start), colour_(colour), font_(std::move(font)), row_(row) {}

  void Draw(wxDC& dc, int x, int y, int, int, wxHtmlRenderingInfo&) override {
    Strike(dc, x, y);
  }

  void DrawInvisible(wxDC&, int, int, wxHtmlRenderingInfo&) override {}

 private:
  void Strike(wxDC& dc, int x, int y) const {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colour_));
    // Neither end has a height, so they are where the letters stand.
    const auto draw = [&](int from, int to, int baseline) {
      dc.DrawRectangle(StrikeLine(font_, x + from, x + to, y + baseline));
    };
    const int width = GetParent()->GetWidth();
    int from = start_.GetPosX();
    // Text that wraps is struck line by line.
    for (int line = start_.GetPosY(); line < GetPosY(); line += row_) {
      draw(from, width, line);
      from = 0;
    }
    draw(from, GetPosX(), GetPosY());
  }

  const StartCell& start_;
  wxColour colour_;
  wxFont font_;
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
          *start, m_WParser->GetActualColor(), *m_WParser->CreateCurrentFont(),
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
