#include "desktop/version_bar.h"

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <initializer_list>
#include <utility>

#include "mandua/note_versions.h"

#include "desktop/language.h"
#include "desktop/theme.h"

namespace mandua::gui {

VersionBar::VersionBar(wxWindow* parent, std::function<void()> other,
                       std::function<void()> keep)
    : wxPanel(parent),
      text_(new wxStaticText(this, wxID_ANY, "", wxDefaultPosition,
                             wxDefaultSize, wxST_ELLIPSIZE_END)),
      other_(new wxButton(this, wxID_ANY, Tr("See the Other One"))),
      keep_(new wxButton(this, wxID_ANY, Tr("Keep This One..."))) {
  Hide();
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(text_, 1, wxALIGN_CENTRE_VERTICAL | wxLEFT, Px(this, 16));
  for (auto* button : {other_, keep_}) {
    row->Add(button, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, Px(this, 8));
  }
  row->AddSpacer(Px(this, 10));
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->Add(row, 1, wxEXPAND | wxTOP | wxBOTTOM, Px(this, 6));
  SetSizer(column);
  const auto on = [](wxButton* button, std::function<void()> run) {
    button->Bind(wxEVT_BUTTON, [run = std::move(run)](wxCommandEvent&) {
      run();
    });
  };
  on(other_, std::move(other));
  on(keep_, std::move(keep));
  Restyle();
}

bool VersionBar::SetCount(std::size_t count) {
  if (count == count_) return false;
  count_ = count;
  if (count > 1) {
    text_->SetLabelText(Utf(TellVersions(count)));
    text_->SetToolTip(Utf(TellVersions(count)));
  }
  Show(count > 1);
  Layout();
  return true;
}

void VersionBar::Restyle() {
  SetBackgroundColour(Colours().raised);
  text_->SetForegroundColour(Colours().warning);
  for (wxWindow* part :
       std::initializer_list<wxWindow*>{text_, other_, keep_}) {
    part->SetFont(UiFont(10));
  }
}

}  // namespace mandua::gui
