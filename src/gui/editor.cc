#include "gui/editor.h"

#include <algorithm>

#include "gui/theme.h"

namespace mandua::gui {

Editor::Editor(wxWindow* parent)
    : wxStyledTextCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxBORDER_NONE) {
  SetCodePage(wxSTC_CP_UTF8);
  ApplyStyles();
  for (int margin = 0; margin < 5; ++margin) SetMarginWidth(margin, 0);
  SetWrapMode(wxSTC_WRAP_WORD);
  SetUseHorizontalScrollBar(false);
  SetEndAtLastLine(false);
  SetExtraAscent(FromDIP(3));
  SetExtraDescent(FromDIP(3));
  SetCaretForeground(kAccent);
  SetCaretWidth(FromDIP(2));
  SetSelBackground(true, kSelection);
  SetTabWidth(4);
  SetUseTabs(false);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    CentreColumn();
    event.Skip();
  });
}

void Editor::Load(const std::string& contents, bool read_only) {
  SetReadOnly(false);
  SetEOLMode(contents.find("\r\n") != std::string::npos ? wxSTC_EOL_CRLF
                                                        : wxSTC_EOL_LF);
  ClearAll();
  AppendTextRaw(contents.data(), static_cast<int>(contents.size()));
  EmptyUndoBuffer();
  GotoPos(0);
  SetReadOnly(read_only);
}

std::string Editor::Bytes() {
  const auto raw = GetTextRaw();
  return std::string(raw.data(), static_cast<std::size_t>(GetTextLength()));
}

void Editor::ApplyStyles() {
  const wxFont body = UiFont(12);
  const wxFont code(wxFontInfo(11).FaceName("JetBrains Mono"));
  StyleSetFont(wxSTC_STYLE_DEFAULT, body);
  StyleSetForeground(wxSTC_STYLE_DEFAULT, kText);
  StyleSetBackground(wxSTC_STYLE_DEFAULT, kSurface);
  StyleClearAll();
  SetLexer(wxSTC_LEX_MARKDOWN);

  for (int style = wxSTC_MARKDOWN_HEADER1; style <= wxSTC_MARKDOWN_HEADER6;
       ++style) {
    StyleSetForeground(style, kBright);
    StyleSetBold(style, true);
  }
  for (const int style : {wxSTC_MARKDOWN_STRONG1, wxSTC_MARKDOWN_STRONG2}) {
    StyleSetForeground(style, kBright);
    StyleSetBold(style, true);
  }
  for (const int style : {wxSTC_MARKDOWN_EM1, wxSTC_MARKDOWN_EM2}) {
    StyleSetItalic(style, true);
  }
  for (const int style :
       {wxSTC_MARKDOWN_CODE, wxSTC_MARKDOWN_CODE2, wxSTC_MARKDOWN_CODEBK}) {
    StyleSetFont(style, code);
    StyleSetForeground(style, kCode);
  }
  for (const int style : {wxSTC_MARKDOWN_ULIST_ITEM, wxSTC_MARKDOWN_OLIST_ITEM,
                          wxSTC_MARKDOWN_LINK}) {
    StyleSetForeground(style, kAccent);
  }
  for (const int style : {wxSTC_MARKDOWN_BLOCKQUOTE, wxSTC_MARKDOWN_HRULE,
                          wxSTC_MARKDOWN_STRIKEOUT}) {
    StyleSetForeground(style, kMuted);
  }
}

void Editor::CentreColumn() {
  const int width = GetClientSize().GetWidth();
  const int margin = std::max(FromDIP(40), (width - FromDIP(760)) / 2);
  SetMargins(margin, margin);
}

}  // namespace mandua::gui
