#include "gui/editor.h"

#include <algorithm>
#include <utility>

#include "gui/theme.h"
#include "mandua/wiki_links.h"

namespace mandua::gui {
namespace {

// The first indicator not used by lexers.
constexpr int kLinkIndicator = wxSTC_INDIC_CONTAINER;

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

Editor::Editor(wxWindow* parent, const Settings& settings)
    : wxStyledTextCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxBORDER_NONE) {
  SetCodePage(wxSTC_CP_UTF8);
  for (int margin = 0; margin < 5; ++margin) SetMarginWidth(margin, 0);
  SetMarginType(0, wxSTC_MARGIN_NUMBER);
  SetUseHorizontalScrollBar(false);
  SetEndAtLastLine(false);
  SetUseTabs(false);
  // The window offers its own context menu.
  UsePopUp(wxSTC_POPUP_NEVER);
  SetDropTarget(new Drop(*this));
  ApplyAppearance(settings);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    CentreColumn();
    event.Skip();
  });
  Bind(wxEVT_KEY_DOWN, &Editor::HandleKeyDown, this);
  Bind(wxEVT_CHAR, &Editor::HandleChar, this);
  Bind(wxEVT_STC_MODIFIED, [this](wxStyledTextEvent& event) {
    const int changes = wxSTC_MOD_INSERTTEXT | wxSTC_MOD_DELETETEXT;
    if (restoring_ && (event.GetModificationType() & changes) != 0 &&
        (restored_at_ < 0 || event.GetPosition() < restored_at_)) {
      restored_at_ = event.GetPosition();
    }
    event.Skip();
  });
  // Note names may contain the characters that separate entries by default.
  AutoCompSetSeparator('\n');
  AutoCompSetTypeSeparator('\x1f');
  AutoCompSetIgnoreCase(true);
  AutoCompSetOrder(wxSTC_ORDER_PERFORMSORT);
  AutoCompSetMaxHeight(10);
  Bind(wxEVT_STC_CHARADDED, [this](wxStyledTextEvent& event) {
    if (event.GetKey() == '[') OfferNames();
    event.Skip();
  });
  Bind(wxEVT_STC_AUTOCOMP_COMPLETED, [this](wxStyledTextEvent& event) {
    CloseLink();
    event.Skip();
  });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    if (event.ControlDown() && follow_) {
      const int position = PositionFromPointClose(event.GetX(), event.GetY());
      if (position >= 0) {
        if (const auto target = LinkAt(position)) return follow_(*target);
      }
    }
    if (vim_.Mode() == VimMode::kVisual ||
        vim_.Mode() == VimMode::kVisualLine) {
      vim_.Reset();
      ShowMode();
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

std::optional<std::string> Editor::LinkAt(int position) {
  const std::string_view text(GetCharacterPointer(),
                              static_cast<std::size_t>(GetTextLength()));
  const auto at = static_cast<std::size_t>(position);
  for (auto& link : FindWikiLinks(text)) {
    if (at >= link.begin && at < link.end) return std::move(link.target);
  }
  return std::nullopt;
}

void Editor::MarkLinks() {
  SetIndicatorCurrent(kLinkIndicator);
  IndicatorClearRange(0, GetTextLength());
  const std::string_view text(GetCharacterPointer(),
                              static_cast<std::size_t>(GetTextLength()));
  for (const auto& link : FindWikiLinks(text)) {
    IndicatorFillRange(static_cast<int>(link.begin),
                       static_cast<int>(link.end - link.begin));
  }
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
      return "INSERT";
    case VimMode::kVisual:
      return "VISUAL";
    case VimMode::kVisualLine:
      return "VISUAL LINE";
    default:
      return "NORMAL";
  }
}

bool Editor::Modal() const {
  return vim_enabled_ && vim_.Mode() != VimMode::kNormal;
}

void Editor::OnModeChange(std::function<void()> callback) {
  mode_changed_ = std::move(callback);
}

void Editor::LeaveModes() {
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
  const auto result =
      vim_.Key(key, text, static_cast<std::size_t>(GetCurrentPos()));
  if (!result.handled) return false;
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
  if (!vim_enabled_) return event.Skip();
  std::string_view key;
  if (event.ControlDown()) {
    if (event.GetKeyCode() == 'R' && !event.AltDown()) key = "<C-r>";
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
        key = "x";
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
  ClearAll();
  AppendTextRaw(contents.data(), static_cast<int>(contents.size()));
  EmptyUndoBuffer();
  GotoPos(0);
  SetReadOnly(read_only);
  MarkLinks();
  ShowMode();
}

std::string Editor::Bytes() {
  const auto raw = GetTextRaw();
  return std::string(raw.data(), static_cast<std::size_t>(GetTextLength()));
}

void Editor::ApplyAppearance(const Settings& settings) {
  line_width_ = settings.line_width;
  line_numbers_ = settings.line_numbers;
  SetWrapMode(settings.word_wrap ? wxSTC_WRAP_WORD : wxSTC_WRAP_NONE);
  SetUseHorizontalScrollBar(!settings.word_wrap);
  SetTabWidth(settings.tab_width);
  SetExtraAscent(Px(this, 3));
  SetExtraDescent(Px(this, 3));
  SetCaretForeground(Colours().accent);
  SetCaretWidth(Px(this, 2));
  SetSelBackground(true, Colours().selection);
  IndicatorSetStyle(kLinkIndicator, wxSTC_INDIC_TEXTFORE);
  IndicatorSetForeground(kLinkIndicator, Colours().accent);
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
  SetSelection(GetTargetStart(), GetTargetEnd());
  return true;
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
  SetLexer(wxSTC_LEX_MARKDOWN);
  StyleSetForeground(wxSTC_STYLE_LINENUMBER, colours.muted);

  for (int style = wxSTC_MARKDOWN_HEADER1; style <= wxSTC_MARKDOWN_HEADER6;
       ++style) {
    StyleSetForeground(style, colours.bright);
    StyleSetBold(style, true);
  }
  for (const int style : {wxSTC_MARKDOWN_STRONG1, wxSTC_MARKDOWN_STRONG2}) {
    StyleSetForeground(style, colours.bright);
    StyleSetBold(style, true);
  }
  for (const int style : {wxSTC_MARKDOWN_EM1, wxSTC_MARKDOWN_EM2}) {
    StyleSetItalic(style, true);
  }
  for (const int style :
       {wxSTC_MARKDOWN_CODE, wxSTC_MARKDOWN_CODE2, wxSTC_MARKDOWN_CODEBK}) {
    StyleSetFont(style, code);
    StyleSetForeground(style, colours.code);
  }
  for (const int style : {wxSTC_MARKDOWN_ULIST_ITEM, wxSTC_MARKDOWN_OLIST_ITEM,
                          wxSTC_MARKDOWN_LINK}) {
    StyleSetForeground(style, colours.accent);
  }
  for (const int style : {wxSTC_MARKDOWN_BLOCKQUOTE, wxSTC_MARKDOWN_HRULE,
                          wxSTC_MARKDOWN_STRIKEOUT}) {
    StyleSetForeground(style, colours.muted);
  }
  Colourise(0, -1);
}

void Editor::CentreColumn() {
  const int width = GetClientSize().GetWidth();
  const int column = Px(this, line_width_);
  const int margin = std::max(Px(this, 40), (width - column) / 2);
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
