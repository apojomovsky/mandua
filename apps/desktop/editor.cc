#include "desktop/editor.h"

#include <wx/clipbrd.h>
#include <wx/dcclient.h>
#include <wx/graphics.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>

#include "mandua/wiki_links.h"

#include "desktop/diagram_view.h"
#include "desktop/language.h"
#include "desktop/marks.h"
#include "desktop/page.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// The first indicator not used by lexers.
constexpr int kLinkIndicator = wxSTC_INDIC_CONTAINER;
constexpr int kDateIndicator = kLinkIndicator + 1;
// Of links that lead to no note: their colour, and the line under them.
constexpr int kMissingIndicator = kDateIndicator + 1;
constexpr int kMissingLineIndicator = kMissingIndicator + 1;
constexpr int kMatchIndicator = kMissingLineIndicator + 1;

// Styles below 32 are free when the application does the styling. Each look has
// four: plain, bold, italic and both.
constexpr int kLooks = 5;
constexpr int kTitleStyle = 4;
constexpr int kCodeStyle = 4 * kLooks;
constexpr int kBlockStyle = kCodeStyle + 1;
constexpr int kTableStyle = kCodeStyle + 2;
constexpr int kSyntaxStyle = kCodeStyle + 3;
constexpr int kHiddenStyle = kCodeStyle + 4;
// Takes up room for a symbol drawn over it.
constexpr int kRoomStyle = kCodeStyle + 5;
// The same for the letter in the box of a task, as wide ticked or not.
constexpr int kTickStyle = kCodeStyle + 6;
// Takes up room for the label of a date.
constexpr int kDateStyle = kCodeStyle + 7;
// Never used, so that it differs from every wanted style.
constexpr char kNoStyle = 31;
// Those from 32 to 39 belong to the control. One for each ink that is not
// plain, in a code block.
constexpr int kInkStyle = 40;
constexpr int kInks = 4;

int StyleOf(const markdown::ByteStyle& byte, bool reveal) {
  using markdown::Look;
  switch (byte.look) {
    case Look::kCode:
      return kCodeStyle;
    case Look::kCodeBlock:
      return byte.ink == markdown::Ink::kPlain
                 ? kBlockStyle
                 : kInkStyle + static_cast<int>(byte.ink) - 1;
    case Look::kTable:
      return kTableStyle;
    case Look::kSyntax:
      return kSyntaxStyle;
    case Look::kHidden:
      return reveal ? kSyntaxStyle : kHiddenStyle;
    default:
      return 4 * static_cast<int>(byte.look) + (byte.bold ? 1 : 0) +
             (byte.italic ? 2 : 0);
  }
}

bool IsBlockStyle(int style) {
  return style == kBlockStyle ||
         (style >= kInkStyle && style < kInkStyle + kInks);
}

std::string ReadClipboard() {
  wxTextDataObject data;
  if (!wxTheClipboard->Open()) return "";
  const bool found = wxTheClipboard->IsSupported(wxDF_UNICODETEXT) &&
                     wxTheClipboard->GetData(data);
  wxTheClipboard->Close();
  return found ? data.GetText().utf8_string() : "";
}

void WriteClipboard(const std::string& text) {
  if (!wxTheClipboard->Open()) return;
  wxTheClipboard->SetData(
      new wxTextDataObject(wxString::FromUTF8(text.data(), text.size())));
  wxTheClipboard->Close();
}

}  // namespace

// Accepts files as well as the text the control already accepted.
class Editor::Drop : public wxDropTarget {
 public:
  explicit Drop(Editor& editor) : editor_(editor) {
    auto* data = new wxDataObjectComposite;
    files_ = new wxFileDataObject;
    text_ = new wxTextDataObject;
    data->Add(files_, /*preferred=*/true);
    data->Add(text_);
    SetDataObject(data);
  }

  wxDragResult OnEnter(wxCoord x, wxCoord y, wxDragResult def) override {
    return editor_.DoDragEnter(x, y, def);
  }

  wxDragResult OnDragOver(wxCoord x, wxCoord y, wxDragResult def) override {
    return editor_.DoDragOver(x, y, def);
  }

  void OnLeave() override { editor_.DoDragLeave(); }

  wxDragResult OnData(wxCoord x, wxCoord y, wxDragResult def) override {
    if (!GetData()) return wxDragNone;
    auto* data = static_cast<wxDataObjectComposite*>(GetDataObject());
    if (data->GetReceivedFormat() != wxDataFormat(wxDF_FILENAME)) {
      return editor_.DoDropText(x, y, text_->GetText()) ? def : wxDragNone;
    }
    editor_.DoDragLeave();
    editor_.GotoPos(editor_.PositionFromPoint(wxPoint(x, y)));
    if (editor_.drop_) editor_.drop_(files_->GetFilenames());
    // Never a move: the original files stay where they are.
    return wxDragCopy;
  }

 private:
  Editor& editor_;
  wxFileDataObject* files_;
  wxTextDataObject* text_;
};

Editor::Editor(SmoothView* parent, const Settings& settings)
    : wxStyledTextCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxBORDER_NONE),
      scroller_(parent),
      insets_(
          *this, *parent,
          [this](const markdown::Inset& inset, int width,
                 std::string& problem) {
            return DrawInset(inset, width, problem);
          },
          [this] {
            if (!wxGetMouseState().LeftIsDown()) ShowLive();
          }) {
  SetCodePage(wxSTC_CP_UTF8);
  for (int margin = 0; margin < 5; ++margin) SetMarginWidth(margin, 0);
  SetMarginType(0, wxSTC_MARGIN_NUMBER);
  SetUseHorizontalScrollBar(false);
  SetUseVerticalScrollBar(false);
  scroller_->Hold(this,
                  {[this] {
                     return TextHeight(0);
                   },
                   [this](int) {
                     // The last line can be scrolled to the top.
                     return (VisibleFromDocLine(GetLineCount()) - 1) *
                            TextHeight(0);
                   },
                   [this] {
                     return GetFirstVisibleLine();
                   },
                   [this](int line) {
                     SetFirstVisibleLine(line);
                   }},
                  /*spare=*/0);
  SetEndAtLastLine(false);
  SetUseTabs(false);
  // The window offers its own context menu.
  UsePopUp(wxSTC_POPUP_NEVER);
  SetDropTarget(new Drop(*this));
  vim_.UseClipboard(ReadClipboard, WriteClipboard);
  ApplyAppearance(settings);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    // Scrolling changes the height only.
    if (event.GetSize().GetWidth() != centred_) {
      centred_ = event.GetSize().GetWidth();
      CentreColumn();
      CallAfter([this] {
        ShowLive();
      });
    }
    event.Skip();
  });
  Bind(wxEVT_KEY_DOWN, &Editor::HandleKeyDown, this);
  Bind(wxEVT_CHAR, &Editor::HandleChar, this);
  Bind(wxEVT_STC_MODIFIED, [this](wxStyledTextEvent& event) {
    const int changes = wxSTC_MOD_INSERTTEXT | wxSTC_MOD_DELETETEXT;
    const auto at = static_cast<std::size_t>(event.GetPosition());
    const auto size = static_cast<std::size_t>(event.GetLength());
    if ((event.GetModificationType() & wxSTC_PERFORMED_UNDO) != 0) {
      undone_ = true;
    }
    if ((event.GetModificationType() & wxSTC_MOD_INSERTTEXT) != 0) {
      typing_.Follow(at, 0, size);
      styles_.insert(at, size, kNoStyle);
      stale_ = true;
    } else if ((event.GetModificationType() & wxSTC_MOD_DELETETEXT) != 0) {
      typing_.Follow(at, size, 0);
      styles_.erase(at, size);
      stale_ = true;
    }
    if (restoring_ && (event.GetModificationType() & changes) != 0 &&
        (restored_at_ < 0 || event.GetPosition() < restored_at_)) {
      restored_at_ = event.GetPosition();
    }
    event.Skip();
  });
  Bind(wxEVT_STC_STYLENEEDED, [this](wxStyledTextEvent&) {
    ShowLive();
  });
  Bind(wxEVT_STC_UPDATEUI, [this](wxStyledTextEvent& event) {
    // Showing symbols moves the text, which must not happen under a drag.
    const bool dragging = wxGetMouseState().LeftIsDown();
    const bool scrolled = (event.GetUpdated() & ~wxSTC_UPDATE_V_SCROLL) == 0;
    if (std::exchange(undone_, false)) typing_.Undo(Contents());
    if (stale_ || !(dragging || scrolled)) ShowLive();
    if (pending_ && LineFromPosition(GetCurrentPos()) !=
                        LineFromPosition(static_cast<int>(pending_->begin))) {
      CallAfter([this] {
        FinishDate();
      });
    }
    scroller_->Follow();
    if (!dragging && !scrolled) {
      scroller_->Uncover(PointFromPosition(GetCurrentPos()).y);
    }
    event.Skip();
  });
  Bind(wxEVT_STC_PAINTED, [this](wxStyledTextEvent&) {
    DrawGlyphs();
  });
  for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
    Bind(type, [this](wxFocusEvent& event) {
      event.Skip();
      CallAfter([this] {
        if (!wxGetMouseState().LeftIsDown()) ShowLive();
        // Looking at another app is not leaving the line.
        const auto* focus = wxWindow::FindFocus();
        if (pending_ && focus != nullptr && focus != this) FinishDate();
      });
    });
  }
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    event.Skip();
    CallAfter([this] {
      ShowLive();
    });
  });
  // Note names may contain the characters that separate entries by default.
  AutoCompSetSeparator('\n');
  AutoCompSetTypeSeparator('\x1f');
  AutoCompSetIgnoreCase(true);
  AutoCompSetOrder(wxSTC_ORDER_PERFORMSORT);
  AutoCompSetMaxHeight(10);
  Bind(wxEVT_STC_CHARADDED, [this](wxStyledTextEvent& event) {
    if (event.GetKey() == '[') OfferNames();
    if (event.GetKey() == ' ' || event.GetKey() == '\t' ||
        event.GetKey() == '\n') {
      EndUndoStep();
    }
    if (event.GetKey() >= ' ') {
      typing_.Type(static_cast<std::size_t>(GetCurrentPos()));
    }
    event.Skip();
  });
  Bind(wxEVT_STC_AUTOCOMP_COMPLETED, [this](wxStyledTextEvent& event) {
    CloseLink();
    event.Skip();
  });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    // Dragging selects text, whatever it goes over.
    if (!event.Dragging()) {
      ShowPointer(event.GetPosition(), event.ControlDown());
    }
    event.Skip();
  });
  for (const auto& type : {wxEVT_KEY_DOWN, wxEVT_KEY_UP}) {
    Bind(type, [this, type](wxKeyEvent& event) {
      event.Skip();
      if (event.GetKeyCode() == WXK_CONTROL) {
        ShowPointer(ScreenToClient(wxGetMousePosition()),
                    type == wxEVT_KEY_DOWN);
      }
    });
  }
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    if (TickAt(event.GetPosition())) return;
    if (const auto* date = DateAt(event.GetPosition());
        date != nullptr && ask_date_ && !event.ShiftDown()) {
      SetFocus();
      GotoPos(static_cast<int>(date->end));
      return ask_date_();
    }
    if (event.ControlDown() && OpenDiagram(event.GetPosition())) return;
    if (event.ControlDown() && follow_) {
      if (const auto link = LinkUnder(event.GetPosition())) {
        return follow_(*link);
      }
    }
    message_.clear();
    if (!vim_.Prompt().empty() || vim_.Mode() == VimMode::kVisual ||
        vim_.Mode() == VimMode::kVisualLine) {
      vim_.Reset();
      ShowMode();
    }
    const auto cell =
        event.ShiftDown() ? std::nullopt : TableAt(event.GetPosition());
    if (cell) {
      SetFocus();
      if (edit_table_ && !GetReadOnly()) return edit_table_(cell->begin);
      return GotoPos(static_cast<int>(cell->begin));
    }
    event.Skip();
  });
}

void Editor::OfferNames() {
  const int position = GetCurrentPos();
  if (!names_ || position < 2 || GetCharAt(position - 2) != '[') return;
  wxString list;
  for (const auto& name : names_()) {
    if (!list.empty()) list += '\n';
    list += wxString::FromUTF8(name.data(), name.size());
  }
  if (!list.empty()) AutoCompShow(0, list);
}

void Editor::CloseLink() {
  const int position = GetCurrentPos();
  if (GetTextRange(position, position + 2) != "]]") {
    InsertText(position, "]]");
  }
  GotoPos(position + 2);
}

std::optional<markdown::Link> Editor::LinkAt(int position) {
  return markdown::LinkAt(Contents(), static_cast<std::size_t>(position));
}

std::optional<markdown::Link> Editor::LinkUnder(const wxPoint& point) {
  if (auto spot = TableAt(point)) return std::move(spot->link);
  const int position = PositionFromPointClose(point.x, point.y);
  return position < 0 ? std::nullopt : LinkAt(position);
}

void Editor::EndUndoStep() {
  // An empty group keeps what comes next from joining what was typed before.
  // Inside a longer one, as that of Vim's insert mode, it does nothing.
  BeginUndoAction();
  EndUndoAction();
}

std::string_view Editor::Contents() {
  return {GetCharacterPointer(), static_cast<std::size_t>(GetTextLength())};
}

void Editor::Change(const markdown::TextEdit& edit) {
  BeginUndoAction();
  SetTargetStart(static_cast<int>(edit.begin));
  SetTargetEnd(static_cast<int>(edit.end));
  ReplaceTargetRaw(edit.text.data(), static_cast<int>(edit.text.size()));
  EndUndoAction();
  SetSelection(static_cast<int>(edit.selection_begin),
               static_cast<int>(edit.selection_end));
  ChooseCaretX();
}

void Editor::EnterTable(std::size_t at) {
  SetFocus();
  GotoPos(static_cast<int>(at));
}

std::optional<std::size_t> Editor::TableUnder() const {
  const auto spot = TableAt(ScreenToClient(wxGetMousePosition()));
  if (!spot) return std::nullopt;
  return spot->begin;
}

void Editor::ChangeTable(const markdown::TextEdit& edit) {
  if (GetReadOnly()) return;
  if (vim_.Mode() != VimMode::kNormal) LeaveModes();
  // The table is taken away and drawn again, which would move what is below.
  const int position = scroller_->Position();
  EndUndoStep();
  Change(edit);
  EndUndoStep();
  ShowLive();
  scroller_->MoveTo(position);
  Uncover(static_cast<std::size_t>(GetCurrentPos()));
  ShowMode();
}

void Editor::ApplyFormat(markdown::Format format) {
  if (GetReadOnly()) return;
  const auto edit = markdown::ApplyFormat(
      format, Contents(), static_cast<std::size_t>(GetSelectionStart()),
      static_cast<std::size_t>(GetSelectionEnd()));
  if (vim_.Mode() != VimMode::kInsert) {
    vim_.Reset();
    ShowMode();
  }
  if (edit) Change(*edit);
}

std::optional<Due> Editor::DueHere() {
  return DueAt(Contents(), static_cast<std::size_t>(GetCurrentPos()));
}

void Editor::SetDate(const std::optional<Due>& due) {
  if (GetReadOnly()) return;
  const auto edit =
      mandua::SetDue(Contents(), static_cast<std::size_t>(GetSelectionStart()),
                     static_cast<std::size_t>(GetSelectionEnd()), due);
  if (vim_.Mode() == VimMode::kVisual || vim_.Mode() == VimMode::kVisualLine) {
    vim_.Reset();
    ShowMode();
  }
  typing_.Forget();
  if (edit) Change(*edit);
}

void Editor::FinishDate() {
  ShowLive();
  if (!pending_) return;
  const auto edit = typing_.Convert(Contents(), *pending_);
  pending_.reset();
  // A step of its own, also while Vim makes one of all that is typed.
  const bool inserting = vim_enabled_ && vim_.Mode() == VimMode::kInsert;
  if (inserting) EndUndoAction();
  BeginUndoAction();
  SetTargetStart(static_cast<int>(edit.begin));
  SetTargetEnd(static_cast<int>(edit.end));
  ReplaceTargetRaw(edit.text.data(), static_cast<int>(edit.text.size()));
  EndUndoAction();
  if (inserting) BeginUndoAction();
}

void Editor::Adopt(const std::string& contents) {
  const auto edit = markdown::EditBetween(Contents(), contents, 0);
  BeginUndoAction();
  SetTargetStart(static_cast<int>(edit.begin));
  SetTargetEnd(static_cast<int>(edit.end));
  ReplaceTargetRaw(edit.text.data(), static_cast<int>(edit.text.size()));
  EndUndoAction();
  SetSavePoint();
}

void Editor::RefreshDates() {
  labels_.clear();
  // Labels take another width, for which lines are laid out again.
  styles_.assign(styles_.size(), kNoStyle);
  StyleSetVisible(kHiddenStyle, false);
  ShowLive();
  Refresh();
}

const Editor::Label& Editor::LabelOf(const markdown::DateWords& date) {
  const Moment now = Now();
  if (now.day != labels_day_) labels_.clear();
  labels_day_ = now.day;
  const std::string words(Contents().substr(date.begin, date.end - date.begin));
  const auto [found, added] =
      labels_.try_emplace(words + (date.done ? "x" : ""));
  Label& label = found->second;
  if (!added) return label;
  label.text = Utf(WithRemind(
      WithRepeat(DateLabel(date.due, now, date.done), date.repeat), date.due));
  label.late = !date.done && date.due.day < now.day;
  label.today = !date.done && date.due.day == now.day;
  GetTextExtent(label.text, &label.width, nullptr, nullptr, nullptr,
                &label_font_);
  label.width += 2 * Px(this, 7);
  while (label.room < words.size() &&
         TextWidth(kDateStyle, words.substr(0, label.room)) < label.width) {
    ++label.room;
  }
  return label;
}

void Editor::NoticeDate() {
  auto found =
      GetReadOnly() ? std::nullopt : typing_.Pending(Contents(), live_, Now());
  const bool same = found.has_value() == pending_.has_value() &&
                    (!found || *found == *pending_);
  if (same) return;
  pending_ = std::move(found);
  SetIndicatorCurrent(kDateIndicator);
  IndicatorClearRange(0, GetTextLength());
  if (pending_) {
    IndicatorFillRange(static_cast<int>(pending_->begin),
                       static_cast<int>(pending_->end - pending_->begin));
  }
  Refresh();
}

void Editor::DrawDates(wxGraphicsContext& gc) {
  const Theme& colours = Colours();
  const wxSize area = GetClientSize();
  int height = 0;
  int descent = 0;
  GetTextExtent("x", nullptr, &height, &descent, nullptr, &label_font_);
  const auto write = [&](const wxString& text, int x, int top,
                         const wxColour& colour) {
    gc.SetFont(label_font_, colour);
    gc.DrawText(text, x, top + baseline_ - (height - descent));
  };
  const auto first = static_cast<std::size_t>(
      PositionFromLine(DocLineFromVisible(GetFirstVisibleLine())));
  for (const auto& date : live_.dates) {
    if (date.end > styles_.size() || date.begin < first) continue;
    const wxPoint at = PointFromPosition(static_cast<int>(date.begin));
    if (at.y > area.GetHeight()) break;
    if (styles_[date.begin] != kDateStyle) continue;
    const Label& label = LabelOf(date);
    const int top = at.y + baseline_ - (height - descent) - Px(this, 1);
    gc.SetPen(*wxTRANSPARENT_PEN);
    if (GetSelectionStart() <= static_cast<int>(date.begin) &&
        GetSelectionEnd() >= static_cast<int>(date.end)) {
      // Selected words would be seen around the label.
      const wxPoint stop =
          PointFromPosition(static_cast<int>(date.begin + label.room));
      gc.SetBrush(wxBrush(colours.selection));
      gc.DrawRectangle(
          at.x, at.y, stop.x - at.x,
          TextHeight(LineFromPosition(static_cast<int>(date.begin))));
    }
    gc.SetBrush(wxBrush(colours.raised));
    gc.DrawRoundedRectangle(at.x, top, label.width, height + Px(this, 2),
                            Px(this, 5));
    write(label.text, at.x + Px(this, 7), at.y,
          label.late    ? colours.overdue
          : label.today ? colours.date
                        : colours.muted);
  }
  if (pending_ && pending_->end <= styles_.size()) {
    const wxPoint at = PointFromPosition(static_cast<int>(pending_->end));
    write(
        wxString::FromUTF8("\xe2\x86\x92 ") + Utf(TypedLabel(*pending_, Now())),
        at.x + Px(this, 14), at.y, colours.muted);
  }
}

const markdown::DateWords* Editor::DateAt(const wxPoint& point) {
  if (GetReadOnly() || !live_preview_) return nullptr;
  const int line = LineFromPosition(PositionFromPoint(point));
  for (const auto& date : live_.dates) {
    const auto begin = static_cast<int>(date.begin);
    if (LineFromPosition(begin) != line) continue;
    if (styles_[date.begin] != kDateStyle) return nullptr;
    const wxPoint at = PointFromPosition(begin);
    const wxRect box(at.x, at.y, LabelOf(date).width, TextHeight(line));
    return box.Contains(point) ? &date : nullptr;
  }
  return nullptr;
}

markdown::Format Editor::TextStyle() {
  return markdown::TextStyleAt(Contents(),
                               static_cast<std::size_t>(GetCurrentPos()));
}

std::vector<markdown::Format> Editor::Formats() {
  if (stale_) ShowLive();
  const auto length = static_cast<std::size_t>(GetTextLength());
  if (stale_ || live_.bytes.size() != length) return {};
  return markdown::FormatsAt({GetCharacterPointer(), length}, live_,
                             static_cast<std::size_t>(GetSelectionStart()),
                             static_cast<std::size_t>(GetSelectionEnd()));
}

int Editor::Indent() const {
  const int width = GetClientSize().GetWidth();
  return std::max(Px(this, 40), (width - Px(this, line_width_)) / 2);
}

void Editor::SetMissing(std::set<std::string> targets) {
  if (missing_ == targets) return;
  missing_ = std::move(targets);
  // Tables are drawn from what is read then.
  stale_ = true;
  ShowLive();
  Refresh();
}

void Editor::MarkLinks() {
  for (const int indicator :
       {kLinkIndicator, kMissingIndicator, kMissingLineIndicator}) {
    SetIndicatorCurrent(indicator);
    IndicatorClearRange(0, GetTextLength());
  }
  const auto& bytes = live_.bytes;
  for (std::size_t i = 0; i < bytes.size();) {
    std::size_t stop = i;
    const bool missing = bytes[i].missing;
    while (stop < bytes.size() && bytes[stop].link &&
           bytes[stop].missing == missing) {
      ++stop;
    }
    if (stop == i) {
      ++i;
      continue;
    }
    const int at = static_cast<int>(i);
    const int size = static_cast<int>(stop - i);
    SetIndicatorCurrent(missing ? kMissingIndicator : kLinkIndicator);
    IndicatorFillRange(at, size);
    if (missing) {
      SetIndicatorCurrent(kMissingLineIndicator);
      IndicatorFillRange(at, size);
    }
    i = stop;
  }
}

void Editor::Unprotect() {
  const auto begin = static_cast<std::size_t>(GetSelectionStart());
  const auto end =
      std::min(static_cast<std::size_t>(GetSelectionEnd()), styles_.size());
  bool any = false;
  for (std::size_t i = begin; i < end; ++i) {
    if (styles_[i] != kHiddenStyle) continue;
    styles_[i] = kSyntaxStyle;
    any = true;
  }
  if (!any) return;
  StartStyling(static_cast<int>(begin));
  SetStyleBytes(static_cast<int>(end - begin), styles_.data() + begin);
  StartStyling(GetTextLength());
  // If nothing changes in the end, it looks as it did.
  CallAfter([this] {
    ShowLive();
  });
}

void Editor::ShowLive() {
  const auto length = static_cast<std::size_t>(GetTextLength());
  // Painted in the middle of a change, which has not been told yet. It comes
  // back here once it is.
  if (styles_.size() != length) return;
  if (stale_) {
    live_ = markdown::ViewLive({GetCharacterPointer(), length});
    if (!missing_.empty()) {
      markdown::MarkMissing(live_, {GetCharacterPointer(), length}, missing_);
    }
    insets_.Set(live_preview_ ? live_.insets : std::vector<markdown::Inset>());
    stale_ = false;
    MarkLinks();
    if (!marked_.empty()) ShowMatches();
  }
  // Matches found while typing in the find bar have to be readable too.
  const bool focused = HasFocus() || GetSelectionStart() != GetSelectionEnd();
  const auto from = static_cast<std::size_t>(
      PositionFromLine(LineFromPosition(GetSelectionStart())));
  const auto to = static_cast<std::size_t>(
      GetLineEndPosition(LineFromPosition(GetSelectionEnd())));
  const auto caret = static_cast<std::size_t>(GetCurrentPos());
  std::string wanted(length, kNoStyle);
  for (std::size_t i = 0; i < length; ++i) {
    wanted[i] = static_cast<char>(StyleOf(
        live_.bytes[i], !live_preview_ || (focused && i >= from && i < to)));
  }
  for (const auto& glyph : live_.glyphs) {
    if (!live_preview_) break;
    const auto begin = glyph.lead;
    const bool rule = glyph.kind == markdown::Glyph::Kind::kRule;
    const bool edited =
        focused &&
        (rule ? caret >= from && glyph.begin >= from && glyph.begin <= to
              : caret > begin && caret < glyph.end);
    for (auto i = begin; i < glyph.end; ++i) {
      wanted[i] = static_cast<char>(edited            ? kSyntaxStyle
                                    : i < glyph.begin ? kHiddenStyle
                                                      : kRoomStyle);
    }
    if (!edited && glyph.kind == markdown::Glyph::Kind::kTask) {
      wanted[glyph.begin + 1] = static_cast<char>(kTickStyle);
    }
  }
  for (const auto& date : live_.dates) {
    if (!live_preview_) break;
    if (focused && caret > date.begin && caret < date.end) continue;
    const auto room = date.begin + LabelOf(date).room;
    for (auto i = date.begin; i < date.end; ++i) {
      wanted[i] = static_cast<char>(i < room ? kDateStyle : kHiddenStyle);
    }
  }
  bool resized = false;
  // Only what differs is touched, so moving the cursor costs two lines.
  for (std::size_t i = 0; i < length;) {
    if (wanted[i] == styles_[i]) {
      ++i;
      continue;
    }
    std::size_t stop = i;
    for (; stop < length && wanted[stop] != styles_[stop]; ++stop) {
      resized = resized || styles_[stop] != kNoStyle;
    }
    StartStyling(static_cast<int>(i));
    SetStyleBytes(static_cast<int>(stop - i), wanted.data() + i);
    i = stop;
  }
  StartStyling(static_cast<int>(length));
  styles_ = std::move(wanted);
  // Lines are wrapped anew when their text changes, but not when showing
  // symbols makes them longer. Setting any style wraps them all again.
  if (resized) StyleSetVisible(kHiddenStyle, false);
  const bool visual =
      vim_.Mode() == VimMode::kVisual || vim_.Mode() == VimMode::kVisualLine;
  insets_.Arrange(
      {.focused = HasFocus(), .extend = !visual, .width = InsetWidth()});
  NoticeDate();
}

wxBitmap Editor::DrawInset(const markdown::Inset& inset, int width,
                           std::string& problem) {
  if (inset.kind == markdown::Inset::Kind::kDiagram) {
    return DrawDiagram(this, inset.source, font_size_, width, problem);
  }
  if (inset.kind == markdown::Inset::Kind::kTable) {
    return TableView(this, table_font_).Draw(*inset.table, width);
  }
  wxImage image = find_image_ ? find_image_(inset.source) : wxImage();
  if (!image.IsOk()) return {};
  if (image.GetWidth() > width) {
    const int height = static_cast<int>(static_cast<double>(image.GetHeight()) *
                                        width / image.GetWidth());
    image.Rescale(width, std::max(height, 1), wxIMAGE_QUALITY_HIGH);
  }
  return wxBitmap(image);
}

std::optional<TableSpot> Editor::TableAt(const wxPoint& point) const {
  const auto* inset = insets_.Under(point);
  if (inset == nullptr || inset->kind != markdown::Inset::Kind::kTable) {
    return std::nullopt;
  }
  auto spot = TableView(this, table_font_)
                  .At(*inset->table, InsetWidth(), insets_.Inside(point));
  if (spot) spot->begin += inset->begin;
  return spot;
}

int Editor::InsetWidth() const {
  return std::min(Px(this, line_width_),
                  GetClientSize().GetWidth() - 2 * Indent());
}

bool Editor::OpenDiagram(const wxPoint& point) {
  using Kind = markdown::Inset::Kind;
  const auto all = insets_.All();
  const std::size_t at = insets_.At(point);
  if (at >= all.size() || all[at].kind != Kind::kDiagram) return false;
  std::vector<std::string> sources;
  std::size_t first = 0;
  for (std::size_t i = 0; i < all.size(); ++i) {
    if (i == at) first = sources.size();
    if (all[i].kind == Kind::kDiagram) sources.push_back(all[i].source);
  }
  ShowDiagrams(this, std::move(sources), first);
  return true;
}

bool Editor::EnterPicture(int key) {
  const int position = GetCurrentPos();
  const int line = LineFromPosition(position);
  const int start = PositionFromLine(line);
  const int end = GetLineEndPosition(line);
  if (GetSelectionStart() != GetSelectionEnd() || insets_.Over(line)) {
    return false;
  }
  if (key == WXK_UP) {
    // The first row of the line, below a picture.
    const auto* above = line > 0 ? insets_.Over(line - 1) : nullptr;
    if (!above || PointFromPosition(position).y != PointFromPosition(start).y) {
      return false;
    }
    GotoPos(PositionFromLine(line - 1));
    return true;
  }
  if (start == end) return false;
  if (key == WXK_BACK && position == start && line > 0) {
    if (const auto* above = insets_.Over(line - 1)) {
      GotoPos(static_cast<int>(above->end));
      return true;
    }
  }
  if (key == WXK_DELETE && position == end) {
    if (const auto* below = insets_.Over(line + 1)) {
      GotoPos(static_cast<int>(below->begin));
      return true;
    }
  }
  return false;
}

wxRect Editor::GlyphArea(const markdown::Glyph& glyph) {
  const auto at = PointFromPosition(static_cast<int>(glyph.begin));
  const auto end = PointFromPosition(static_cast<int>(glyph.end));
  return {at.x, at.y, end.x - at.x,
          TextHeight(LineFromPosition(static_cast<int>(glyph.begin)))};
}

// Blocks of code are a little wider than the text, with round corners.
void Editor::DrawCode(wxGraphicsContext& gc) {
  const Theme& colours = Colours();
  const wxSize area = GetClientSize();
  const int margin = Px(this, 10);
  const int left = GetMarginWidth(0) + GetMarginLeft();
  const int right = area.GetWidth() - GetMarginRight();
  const int row = TextHeight(0);
  const auto is_code = [this](int line) {
    if (line < 0 || line >= GetLineCount()) return false;
    // A picture is there instead.
    if (insets_.Over(line) != nullptr) return false;
    const auto at = static_cast<std::size_t>(PositionFromLine(line));
    return at < styles_.size() && IsBlockStyle(styles_[at]);
  };
  gc.SetPen(*wxTRANSPARENT_PEN);
  const int last = DocLineFromVisible(GetFirstVisibleLine() + LinesOnScreen());
  int line = DocLineFromVisible(GetFirstVisibleLine());
  for (; line <= last && line < GetLineCount(); ++line) {
    if (!is_code(line) || !GetLineVisible(line)) continue;
    const int top = PointFromPosition(PositionFromLine(line)).y;
    const int height = row * WrapCount(line);
    const bool begins = !is_code(line - 1);
    const bool ends = !is_code(line + 1);
    for (const bool first : {true, false}) {
      const int x = first ? left - margin : right;
      // The part of a rounded box that is outside the text.
      gc.PushState();
      // The control leaves drawing limited to the text.
      const wxRect strip = wxRect(x, top, margin, height).Intersect(area);
      gc.ResetClip();
      gc.Clip(strip.x, strip.y, strip.width, strip.height);
      gc.SetBrush(wxBrush(colours.surface));
      gc.DrawRectangle(x, top, margin, height);
      gc.SetBrush(wxBrush(colours.raised));
      const int up = begins ? 0 : margin;
      const int down = ends ? 0 : margin;
      gc.DrawRoundedRectangle(left - margin, top - up,
                              right - left + 2 * margin, height + up + down,
                              Px(this, 8));
      gc.PopState();
    }
  }
}

void Editor::DrawGlyphs() {
  using Kind = markdown::Glyph::Kind;
  wxPaintDC dc(this);
  const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
  DrawStrikes(dc);
  insets_.Paint(dc);
  DrawCode(*gc);
  DrawDates(*gc);
  const Theme& colours = Colours();
  const wxSize area = GetClientSize();
  const auto first = static_cast<std::size_t>(
      PositionFromLine(DocLineFromVisible(GetFirstVisibleLine())));
  for (const auto& glyph : live_.glyphs) {
    if (glyph.end > styles_.size() || glyph.begin < first) continue;
    const wxRect box = GlyphArea(glyph);
    if (box.y > area.GetHeight()) break;
    if (styles_[glyph.begin] != kRoomStyle) continue;
    if (!GetLineVisible(LineFromPosition(static_cast<int>(glyph.begin)))) {
      continue;
    }
    if (glyph.kind == Kind::kBullet) {
      DrawBullet(*gc, this, box);
    } else if (glyph.kind == Kind::kQuote) {
      gc->SetPen(*wxTRANSPARENT_PEN);
      gc->SetBrush(wxBrush(colours.accent));
      gc->DrawRectangle(box.x, box.y, Px(this, 3), box.height);
    } else if (glyph.kind == Kind::kRule) {
      DrawRule(*gc, this, {box.x, box.y, Px(this, line_width_), box.height});
    } else {
      DrawTask(*gc, this, box, glyph.done);
    }
  }
}

wxFont Editor::FontOf(int style) {
  wxFont font = StyleGetFont(style);
  // It gives whole points.
  font.SetFractionalPointSize(StyleGetSizeFractional(style) / 100.0);
  return font;
}

int Editor::Baseline() {
  // As the control works it out: from the tallest style.
  int ascent = 0;
  for (int style = 0; style <= kRoomStyle; ++style) {
    int height = 0;
    int descent = 0;
    const wxFont font = FontOf(style);
    GetTextExtent("-", nullptr, &height, &descent, nullptr, &font);
    ascent = std::max(ascent, height - descent);
  }
  return ascent + GetExtraAscent();
}

void Editor::DrawStrikes(wxDC& dc) {
  // The control has its own, but always at the same height for every size.
  dc.SetPen(*wxTRANSPARENT_PEN);
  const auto& bytes = live_.bytes;
  const int height = GetClientSize().GetHeight();
  const std::size_t length = std::min(bytes.size(), styles_.size());
  auto at = static_cast<std::size_t>(
      PositionFromLine(DocLineFromVisible(GetFirstVisibleLine())));
  while (at < length) {
    if (!bytes[at].strike || styles_[at] == kHiddenStyle) {
      ++at;
      continue;
    }
    const int position = static_cast<int>(at);
    const wxPoint start = PointFromPosition(position);
    if (start.y > height) break;
    // Until the style changes or the text goes on in the next row.
    const char style = styles_[at];
    int end = start.x;
    int next = position;
    while (static_cast<std::size_t>(next) < length &&
           bytes[static_cast<std::size_t>(next)].strike &&
           styles_[static_cast<std::size_t>(next)] == style) {
      const wxPoint letter = PointFromPosition(next);
      if (letter.y != start.y) break;
      const int after = PositionAfter(next);
      end = letter.x + TextWidth(style, GetTextRange(next, after));
      next = after;
    }
    at = static_cast<std::size_t>(std::max(next, position + 1));
    if (!GetLineVisible(LineFromPosition(position))) continue;
    dc.SetBrush(wxBrush(StyleGetForeground(style)));
    dc.DrawRectangle(
        StrikeLine(FontOf(style), start.x, end, start.y + baseline_));
  }
}

int Editor::PixelOf(std::size_t position) {
  // Lines are otherwise wrapped only when there is time.
  int end = GetLineCount() - 1;
  while (end > 0 && !GetLineVisible(end)) --end;
  EnsureVisible(end);
  const int at = static_cast<int>(
      std::min(position, static_cast<std::size_t>(GetTextLength())));
  const int line = LineFromPosition(at);
  const int below =
      PointFromPosition(at).y - PointFromPosition(PositionFromLine(line)).y;
  return VisibleFromDocLine(line) * TextHeight(0) + below;
}

const markdown::Glyph* Editor::TaskAt(const wxPoint& point) {
  if (GetReadOnly() || !live_preview_) return nullptr;
  // Only those on the line under the pointer, as a note may have many.
  const int line = LineFromPosition(PositionFromPoint(point));
  const auto begin = static_cast<std::size_t>(PositionFromLine(line));
  const auto end = static_cast<std::size_t>(GetLineEndPosition(line));
  for (const auto& glyph : live_.glyphs) {
    if (glyph.begin > end) break;
    if (glyph.begin >= begin && glyph.kind == markdown::Glyph::Kind::kTask &&
        GlyphArea(glyph).Contains(point)) {
      return &glyph;
    }
  }
  return nullptr;
}

bool Editor::TickAt(const wxPoint& point) {
  const auto* task = TaskAt(point);
  if (task == nullptr) return false;
  Tick(task->begin);
  return true;
}

bool Editor::ToggleTask() {
  return !GetReadOnly() && Tick(static_cast<std::size_t>(GetCurrentPos()));
}

bool Editor::Tick(std::size_t position) {
  const Moment now = Now();
  const auto tick = TickTask(Contents(), position, now.day);
  if (!tick) return false;
  // Vim keeps its place, as little changes.
  SetTargetStart(static_cast<int>(tick->edit.begin));
  SetTargetEnd(static_cast<int>(tick->edit.end));
  ReplaceTarget(Utf(tick->edit.text));
  if (tick->next && again_) again_(*tick->next);
  return true;
}

void Editor::ShowPointer(const wxPoint& point, bool control) {
  using Kind = markdown::Inset::Kind;
  const auto* picture = insets_.Under(point);
  const bool diagram = picture != nullptr && picture->kind == Kind::kDiagram;
  int pointer = wxSTC_CURSORNORMAL;
  // A click on a cell is to write in it.
  if (picture != nullptr && picture->kind != Kind::kTable) {
    pointer = wxSTC_CURSORARROW;
  }
  const auto link = (control && follow_) || !missing_.empty() ? LinkUnder(point)
                                                              : std::nullopt;
  if (TaskAt(point) != nullptr || DateAt(point) != nullptr ||
      (control && (diagram || (follow_ && link)))) {
    // Scintilla has a hand too, which wxWidgets gives no name.
    pointer = 8;
  }
  if (pointer != GetSTCCursor()) SetSTCCursor(pointer);
  wxString hint;
  if (link && link->wiki && missing_.contains(link->target)) {
    hint = Tr("There is no such note yet. Following the link creates it");
  } else if (link && control && markdown::IsWebAddress(link->target)) {
    // The text may say another.
    hint = Utf(link->target);
  }
  if (hint != GetToolTipText()) SetToolTip(hint);
}

wxString Editor::VimPrompt() const {
  const auto& prompt = vim_.Prompt();
  return wxString::FromUTF8(prompt.data(), prompt.size());
}

void Editor::SetVim(bool enabled) {
  LeaveModes();
  vim_enabled_ = enabled;
  ShowMode();
}

wxString Editor::ModeName() const {
  if (!vim_enabled_) return "";
  switch (vim_.Mode()) {
    case VimMode::kInsert:
      return Tr("INSERT");
    case VimMode::kVisual:
      return Tr("VISUAL");
    case VimMode::kVisualLine:
      return Tr("VISUAL LINE");
    default:
      return Tr("NORMAL");
  }
}

bool Editor::Modal() const {
  return vim_enabled_ &&
         (vim_.Mode() != VimMode::kNormal || !vim_.Prompt().empty());
}

void Editor::OnModeChange(std::function<void()> callback) {
  mode_changed_ = std::move(callback);
}

void Editor::LeaveModes() {
  message_.clear();
  if (vim_.Mode() == VimMode::kInsert) EndUndoAction();
  vim_.Reset();
}

void Editor::ShowMode() {
  const bool block = vim_enabled_ && vim_.Mode() != VimMode::kInsert;
  SetCaretStyle(block ? wxSTC_CARETSTYLE_BLOCK : wxSTC_CARETSTYLE_LINE);
  if (mode_changed_) mode_changed_();
}

bool Editor::Feed(std::string_view key) {
  // Read in place: copying a large note on every command would be slow.
  const std::string_view text(GetCharacterPointer(),
                              static_cast<std::size_t>(GetTextLength()));
  const VimMode before = vim_.Mode();
  if (key == "<C-d>" || key == "<C-u>") {
    // Half of what is on screen, where a long line takes several rows.
    const int half = std::max(1, LinesOnScreen() / 2);
    const int step = key == "<C-d>" ? half : -half;
    const int line = LineFromPosition(GetCurrentPos());
    const int there = DocLineFromVisible(VisibleFromDocLine(line) + step);
    vim_.SetHalfPage(static_cast<std::size_t>(std::abs(there - line)));
    if (before != VimMode::kInsert) LineScroll(0, step);
  }
  const auto result =
      vim_.Key(key, text, static_cast<std::size_t>(GetCurrentPos()));
  if (!result.handled) return false;
  message_ = wxString::FromUTF8(result.message.data(), result.message.size());
  const VimMode mode = vim_.Mode();
  if (GetReadOnly() && (result.edit || mode == VimMode::kInsert)) {
    vim_.Reset();
    return true;
  }
  const bool starts_insert =
      before != VimMode::kInsert && mode == VimMode::kInsert;
  // Entering insert mode and everything typed in it undo as one step.
  if (starts_insert) BeginUndoAction();
  if (result.edit) {
    SetTargetStart(static_cast<int>(result.edit->begin));
    SetTargetEnd(static_cast<int>(result.edit->end));
    ReplaceTargetRaw(result.edit->text.data(),
                     static_cast<int>(result.edit->text.size()));
  }
  const auto begin = static_cast<int>(result.selection_begin);
  const auto end = static_cast<int>(result.selection_end);
  if (result.history != VimResult::History::kNone) {
    Restore(result.history);
  } else if (begin != end) {
    const bool backwards = static_cast<int>(result.cursor) == begin;
    SetSelection(backwards ? end : begin, backwards ? begin : end);
  } else {
    GotoPos(static_cast<int>(result.cursor));
    ChooseCaretX();
  }
  if (before == VimMode::kInsert && mode != VimMode::kInsert) EndUndoAction();
  ShowMode();
  if (result.command && act_) act_(*result.command);
  return true;
}

void Editor::Restore(VimResult::History history) {
  restored_at_ = -1;
  restoring_ = true;
  if (history == VimResult::History::kUndo) {
    Undo();
  } else {
    Redo();
  }
  restoring_ = false;
  if (restored_at_ < 0) return;
  // Vim leaves the cursor where the change starts, not after the restored text.
  const std::string_view text(GetCharacterPointer(),
                              static_cast<std::size_t>(GetTextLength()));
  GotoPos(static_cast<int>(
      Vim::Rest(text, static_cast<std::size_t>(restored_at_))));
  ChooseCaretX();
}

void Editor::HandleKeyDown(wxKeyEvent& event) {
  const int code = event.GetKeyCode();
  const bool paste =
      (code == 'V' && event.GetModifiers() == wxMOD_CONTROL) ||
      (code == WXK_INSERT && event.GetModifiers() == wxMOD_SHIFT);
  if (paste && paste_ && paste_()) return;
  const bool types = !vim_enabled_ || vim_.Mode() == VimMode::kInsert;
  switch (code) {
    case WXK_LEFT:
    case WXK_RIGHT:
    case WXK_UP:
    case WXK_DOWN:
    case WXK_HOME:
    case WXK_END:
    case WXK_PAGEUP:
    case WXK_PAGEDOWN:
    case WXK_SHIFT:
    case WXK_CONTROL:
    case WXK_ALT:
    case WXK_ESCAPE:
      break;
    default:
      if (!event.ControlDown() || code == 'X' || code == 'V' ||
          code == WXK_BACK || code == WXK_DELETE) {
        Unprotect();
      }
  }
  if (code == WXK_RETURN && event.GetModifiers() == wxMOD_NONE && types &&
      !AutoCompActive() && !GetReadOnly() &&
      GetSelectionStart() == GetSelectionEnd()) {
    if (const auto edit = markdown::ContinueLine(
            Contents(), static_cast<std::size_t>(GetCurrentPos()))) {
      Change(*edit);
      EnsureCaretVisible();
      return;
    }
    // Apart from the word before it.
    EndUndoStep();
  }
  if (types && !AutoCompActive() && !GetReadOnly() && HandleItem(event)) {
    return;
  }
  if (types && event.GetModifiers() == wxMOD_NONE && !AutoCompActive() &&
      EnterPicture(code)) {
    return;
  }
  if (!vim_enabled_) return event.Skip();
  std::string_view key;
  if (event.ControlDown()) {
    if (event.GetModifiers() == wxMOD_CONTROL) {
      if (code == 'R') key = "<C-r>";
      if (code == 'D') key = "<C-d>";
      if (code == 'U') key = "<C-u>";
    }
  } else {
    switch (event.GetKeyCode()) {
      case WXK_ESCAPE:
        key = "<Esc>";
        break;
      case WXK_RETURN:
        key = "<CR>";
        break;
      case WXK_BACK:
        key = "<BS>";
        break;
      case WXK_LEFT:
        key = "<Left>";
        break;
      case WXK_RIGHT:
        key = "<Right>";
        break;
      case WXK_UP:
        key = "<Up>";
        break;
      case WXK_DOWN:
        key = "<Down>";
        break;
      case WXK_DELETE:
        key = "<Del>";
        break;
      case WXK_TAB:
        key = "<Tab>";
        break;
      default:
        break;
    }
  }
  // Insert mode types normally; only Esc belongs to Vim there, unless it is
  // needed to dismiss the list of note names.
  if (vim_.Mode() == VimMode::kInsert && (key != "<Esc>" || AutoCompActive())) {
    return event.Skip();
  }
  if (key.empty() || (!Feed(key) && key != "<Tab>")) event.Skip();
}

// Tab moves the items of a list, and erasing takes a mark away as a whole.
bool Editor::HandleItem(const wxKeyEvent& event) {
  const int code = event.GetKeyCode();
  const auto begin = static_cast<std::size_t>(GetSelectionStart());
  const auto end = static_cast<std::size_t>(GetSelectionEnd());
  if (code == WXK_TAB && (event.GetModifiers() & ~wxMOD_SHIFT) == 0 &&
      markdown::HasItems(Contents(), begin, end)) {
    ApplyFormat(event.ShiftDown() ? markdown::Format::kOutdent
                                  : markdown::Format::kIndent);
    return true;
  }
  if (code != WXK_BACK || event.GetModifiers() != wxMOD_NONE || begin != end) {
    return false;
  }
  const auto edit = markdown::EraseMark(Contents(), begin);
  if (edit) Change(*edit);
  return edit.has_value();
}

void Editor::HandleChar(wxKeyEvent& event) {
  const wxChar typed = event.GetUnicodeKey();
  if (!vim_enabled_ || typed < ' ' || typed == WXK_DELETE) return event.Skip();
  // The buffer may point into the string, which therefore has to outlive it.
  const wxString character{wxUniChar(typed)};
  const auto utf8 = character.utf8_str();
  if (!Feed(std::string_view(utf8.data(), utf8.length()))) event.Skip();
}

void Editor::Load(const std::string& contents, bool read_only) {
  LeaveModes();
  SetReadOnly(false);
  SetEOLMode(contents.find("\r\n") != std::string::npos ? wxSTC_EOL_CRLF
                                                        : wxSTC_EOL_LF);
  insets_.Clear();
  ClearAll();
  AppendTextRaw(contents.data(), static_cast<int>(contents.size()));
  EmptyUndoBuffer();
  typing_ = {};
  pending_.reset();
  undone_ = false;
  GotoPos(0);
  SetReadOnly(read_only);
  ShowMode();
}

void Editor::GoTo(std::size_t position) {
  // Without scrolling, which would leave it at the edge.
  SetEmptySelection(static_cast<int>(
      std::min(position, static_cast<std::size_t>(GetTextLength()))));
  // Once a note just opened has its size.
  CallAfter([this] {
    Uncover(static_cast<std::size_t>(GetCurrentPos()));
  });
}

void Editor::Reveal(std::size_t begin, std::size_t end) {
  SetSelection(static_cast<int>(begin), static_cast<int>(end));
  // A picture may give way to its source, which moves the rest.
  ShowLive();
  Uncover(begin);
}

std::size_t Editor::InSight() {
  const int cursor = GetCurrentPos();
  const int y = PointFromPosition(cursor).y;
  const bool shows = y >= 0 && y < GetClientSize().GetHeight();
  return static_cast<std::size_t>(
      shows ? cursor
            : PositionFromLine(DocLineFromVisible(GetFirstVisibleLine())));
}

void Editor::Uncover(std::size_t position) {
  scroller_->Reveal(PixelOf(position), TextHeight(0));
}

std::string Editor::Bytes() {
  const auto raw = GetTextRaw();
  return std::string(raw.data(), static_cast<std::size_t>(GetTextLength()));
}

void Editor::ApplyAppearance(const Settings& settings) {
  live_preview_ = settings.live_preview;
  line_width_ = settings.line_width;
  line_numbers_ = settings.line_numbers;
  SetWrapMode(settings.word_wrap ? wxSTC_WRAP_WORD : wxSTC_WRAP_NONE);
  SetUseHorizontalScrollBar(!settings.word_wrap);
  SetTabWidth(settings.tab_width);
  SetCaretForeground(Colours().accent);
  SetCaretWidth(Px(this, 2));
  SetSelBackground(true, Colours().selection);
  IndicatorSetStyle(kLinkIndicator, wxSTC_INDIC_TEXTFORE);
  IndicatorSetForeground(kLinkIndicator, Colours().link);
  IndicatorSetStyle(kMissingIndicator, wxSTC_INDIC_TEXTFORE);
  IndicatorSetForeground(kMissingIndicator, Colours().muted);
  IndicatorSetStyle(kMissingLineIndicator, wxSTC_INDIC_DASH);
  IndicatorSetForeground(kMissingLineIndicator, Colours().muted);
  IndicatorSetStyle(kDateIndicator, wxSTC_INDIC_DOTS);
  IndicatorSetForeground(kDateIndicator, Colours().date);
  IndicatorSetStyle(kMatchIndicator, wxSTC_INDIC_ROUNDBOX);
  IndicatorSetForeground(kMatchIndicator, Colours().accent);
  IndicatorSetAlpha(kMatchIndicator, 70);
  IndicatorSetOutlineAlpha(kMatchIndicator, 110);
  IndicatorSetUnder(kMatchIndicator, true);
  ApplyStyles(settings);
  CentreColumn();
}

bool Editor::Find(const wxString& needle, bool forward) {
  if (needle.empty()) return false;
  SetSearchFlags(0);
  const int length = GetTextLength();
  const auto search = [&](int from, int to) {
    SetTargetStart(from);
    SetTargetEnd(to);
    return SearchInTarget(needle) >= 0;
  };
  // A reversed target range searches backwards.
  const bool found =
      forward ? search(GetSelectionEnd(), length) || search(0, length)
              : search(GetSelectionStart(), 0) || search(length, 0);
  if (!found) return false;
  Reveal(static_cast<std::size_t>(GetTargetStart()),
         static_cast<std::size_t>(GetTargetEnd()));
  return true;
}

Editor::Place Editor::Matches(const wxString& needle) {
  Place place;
  SetSearchFlags(0);
  const int length = GetTextLength();
  for (int from = 0; from < length;) {
    SetTargetStart(from);
    SetTargetEnd(length);
    if (SearchInTarget(needle) < 0) break;
    ++place.all;
    if (GetTargetStart() <= GetSelectionStart()) place.at = place.all;
    from = std::max(GetTargetEnd(), from + 1);
  }
  return place;
}

void Editor::MarkMatches(const wxString& needle) {
  if (needle.empty() && marked_.empty()) return;
  marked_ = needle;
  ShowMatches();
}

void Editor::ShowMatches() {
  const int length = GetTextLength();
  SetIndicatorCurrent(kMatchIndicator);
  IndicatorClearRange(0, length);
  if (marked_.empty()) return;
  SetSearchFlags(0);
  for (int from = 0; from < length;) {
    SetTargetStart(from);
    SetTargetEnd(length);
    if (SearchInTarget(marked_) < 0) break;
    from = std::max(GetTargetEnd(), from + 1);
    IndicatorFillRange(GetTargetStart(), GetTargetEnd() - GetTargetStart());
  }
}

void Editor::ReplaceMatch(const wxString& needle, const wxString& with) {
  if (needle.empty() || GetReadOnly()) return;
  const int begin = GetSelectionStart();
  const int end = GetSelectionEnd();
  SetSearchFlags(0);
  SetTargetStart(begin);
  SetTargetEnd(end);
  if (SearchInTarget(needle) != begin || GetTargetEnd() != end) return;
  EndUndoStep();
  ReplaceTarget(with);
  EndUndoStep();
  // The next one is looked for from here, past what was just written.
  SetEmptySelection(GetTargetEnd());
}

int Editor::ReplaceMatches(const wxString& needle, const wxString& with) {
  if (needle.empty() || GetReadOnly()) return 0;
  int count = 0;
  SetSearchFlags(0);
  BeginUndoAction();
  for (int from = 0; from < GetTextLength();) {
    SetTargetStart(from);
    SetTargetEnd(GetTextLength());
    if (SearchInTarget(needle) < 0) break;
    ReplaceTarget(with);
    from = GetTargetEnd();
    ++count;
  }
  EndUndoAction();
  return count;
}

void Editor::ApplyStyles(const Settings& settings) {
  const Theme& colours = Colours();
  wxFont body = UiFont(settings.font_size);
  body.SetFaceName(wxString::FromUTF8(settings.editor_font.c_str()));
  wxFont code = UiFont(settings.font_size - 1);
  code.SetFaceName("JetBrains Mono");
  StyleSetFont(wxSTC_STYLE_DEFAULT, body);
  StyleSetForeground(wxSTC_STYLE_DEFAULT, colours.text);
  StyleSetBackground(wxSTC_STYLE_DEFAULT, colours.surface);
  StyleClearAll();
  SetLexer(wxSTC_LEX_CONTAINER);
  StyleSetForeground(wxSTC_STYLE_LINENUMBER, colours.muted);

  // Every line is as tall as the largest style, so headings stay moderate.
  const double live_sizes[kLooks] = {1, kTitleScale, kSubtitleScale,
                                     kSectionScale, 1};
  for (int style = 0; style < 4 * kLooks; ++style) {
    const int look = style / 4;
    const bool heading = look >= 1 && look <= 3;
    const bool bold = heading || style % 2 == 1;
    StyleSetSizeFractional(
        style, static_cast<int>(body.GetFractionalPointSize() * 100 *
                                (live_preview_ ? live_sizes[look] : 1)));
    StyleSetBold(style, bold);
    StyleSetItalic(style, style % 4 >= 2);
    StyleSetForeground(style, look == 4 ? colours.muted
                              : bold    ? colours.bright
                                        : colours.text);
  }
  for (const int style : {kCodeStyle, kBlockStyle, kTableStyle}) {
    StyleSetFont(style, code);
    StyleSetForeground(style,
                       style == kTableStyle ? colours.text : colours.code);
    if (style != kTableStyle) StyleSetBackground(style, colours.raised);
  }
  StyleSetEOLFilled(kBlockStyle, true);
  // In the order of `markdown::Ink`.
  int ink = kInkStyle;
  for (const wxColour& colour : {colours.code_keyword, colours.code_string,
                                 colours.code_number, colours.muted}) {
    StyleSetFont(ink, code);
    StyleSetForeground(ink, colour);
    StyleSetBackground(ink, colours.raised);
    StyleSetEOLFilled(ink, true);
    ++ink;
  }
  StyleSetForeground(kSyntaxStyle, colours.muted);
  StyleSetVisible(kHiddenStyle, false);
  StyleSetForeground(kRoomStyle, colours.surface);
  // As large as fits in a line, so that it is wider than any label.
  StyleSetSizeFractional(
      kDateStyle,
      static_cast<int>(body.GetFractionalPointSize() * 100 * kRowScale));
  StyleSetForeground(kDateStyle, colours.surface);
  // Every letter of this font is as wide as a blank, which has to be like the
  // blank of the text for the box to fit.
  StyleSetFont(kTickStyle, code);
  StyleSetForeground(kTickStyle, colours.surface);
  int blank = 0;
  int letter = 0;
  const wxFont text = FontOf(kRoomStyle);
  GetTextExtent(" ", &blank, nullptr, nullptr, nullptr, &text);
  GetTextExtent("x", &letter, nullptr, nullptr, nullptr, &code);
  StyleSetSizeFractional(
      kTickStyle, static_cast<int>(code.GetFractionalPointSize() * 100 * blank /
                                   std::max(letter, 1)));
  styles_.assign(static_cast<std::size_t>(GetTextLength()), kNoStyle);
  font_size_ = settings.font_size;
  label_font_ = body;
  label_font_.SetFractionalPointSize(body.GetFractionalPointSize() * 0.9);
  labels_.clear();
  SpaceLines(settings);
  baseline_ = Baseline();
  table_font_ = body;
  insets_.SetLook(kHiddenStyle, UiFont(settings.font_size - 1));
  insets_.Clear();
  stale_ = true;
  ShowLive();
}

// The control makes every line as high as its largest style, which is more than
// titles need: they are mostly alone in their line.
void Editor::SpaceLines(const Settings& settings) {
  int above = Px(this, 3);
  int below = above;
  if (live_preview_) {
    SetExtraAscent(0);
    const Row row = RowOf(this, settings);
    above = row.ascent - Baseline();
    below = 0;
    SetExtraAscent(above);
    SetExtraDescent(below);
    below = row.Height() - TextHeight(0);
  }
  SetExtraAscent(above);
  SetExtraDescent(below);
}

void Editor::CentreColumn() {
  const int margin = Indent();
  if (line_numbers_) {
    // The number margin is right-aligned, so it can take the whole left side
    // and keep the numbers next to the text.
    SetMarginWidth(0, margin - Px(this, 12));
    SetMargins(Px(this, 12), margin);
  } else {
    SetMarginWidth(0, 0);
    SetMargins(margin, margin);
  }
}

}  // namespace mandua::gui
