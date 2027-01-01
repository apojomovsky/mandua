#include "desktop/away_dialog.h"

#include <wx/sizer.h>

#include <exception>

#include "mandua/settings.h"

#include "desktop/language.h"
#include "desktop/markdown_view.h"
#include "desktop/palette.h"
#include "desktop/scroll.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 480;
constexpr int kPageWidth = 660;
constexpr int kPageHeight = 560;

Settings Preferences(const std::filesystem::path& root) {
  try {
    return LoadSettings(root);
  } catch (const std::exception&) {
    return {};
  }
}

}  // namespace

void ShowPage(wxWindow* parent, const std::filesystem::path& root,
              const wxString& title, const std::string& text) {
  // Before the view, which reads it until the end.
  const auto settings = Preferences(root);
  wxDialog dialog(parent, wxID_ANY, title);
  MatchTitleBar(&dialog);
  dialog.SetFont(UiFont(10));
  auto* view = new SmoothView(&dialog);
  auto* page = new MarkdownView(view, {}, settings);
  page->OnFollow([](const std::string&) {});
  auto* close = new wxButton(&dialog, wxID_CANCEL, Tr("Close"));
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  view->SetMinSize(wxSize(Px(&dialog, kPageWidth), Px(&dialog, kPageHeight)));
  sizer->Add(view, 1, wxEXPAND);
  sizer->Add(close, 0, wxALIGN_RIGHT | wxALL, Px(&dialog, 16));
  dialog.SetSizer(sizer);
  FitDialog(&dialog);
  page->Render("page", text, Px(&dialog, 18));
  dialog.CentreOnParent();
  close->SetFocus();
  dialog.ShowModal();
}

void ShowAwayPage(wxWindow* parent, const std::filesystem::path& root) {
  ShowPage(parent, root, Tr("Away from home"), sync::AwayPage());
}

AwayDialog::AwayDialog(wxWindow* parent, const std::filesystem::path& root)
    : wxDialog(parent, wxID_ANY, Tr("Away from home")),
      root_(root),
      choice_(root, [this] {
        // Called on another thread.
        CallAfter([this] {
          Follow();
        });
      }) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  auto* title = new wxStaticText(this, wxID_ANY, Tr(sync::kAwayQuestion));
  title->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->SetMinSize(Px(this, kWidth), -1);
  column->Add(title, 0, wxBOTTOM, Px(this, 10));
  for (const auto& paragraph : sync::AwayExplanation()) {
    auto* text = new wxStaticText(this, wxID_ANY, Utf(paragraph));
    text->Wrap(Px(this, kWidth));
    column->Add(text, 0, wxBOTTOM, Px(this, 10));
  }
  how_ = new wxButton(this, wxID_ANY, Tr("How does this work?"));
  column->Add(how_, 0, wxTOP | wxBOTTOM, Px(this, 4));
  status_ = new wxStaticText(this, wxID_ANY, "");
  column->Add(status_, 0, wxTOP | wxBOTTOM, Px(this, 10));
  own_ = new wxButton(this, wxID_ANY, Tr("My Own Relay..."));
  home_ = new wxButton(this, wxID_ANY, Tr("Only at Home"));
  relay_ = new wxButton(this, wxID_ANY, Tr("Use a Relay"));
  how_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ShowAwayPage(this, root_);
  });
  own_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    UseOwn();
  });
  home_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Choose(/*relay=*/false);
  });
  relay_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Choose(/*relay=*/true);
  });
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->AddStretchSpacer(1);
  buttons->Add(own_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(home_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(relay_);
  column->Add(buttons, 0, wxEXPAND | wxTOP, Px(this, 10));
  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(margin);
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() != WXK_ESCAPE) return event.Skip();
    EndModal(wxID_CANCEL);
  });
  Follow();
  how_->SetFocus();
  CentreOnParent();
}

void AwayDialog::Choose(bool relay) {
  told_ = true;
  choice_.Choose(relay ? sync::PublicRelays() : std::vector<std::string>());
  Follow();
}

void AwayDialog::UseOwn() {
  Palette palette(this, Tr("Address of your relay"), [](const wxString& query) {
    std::vector<ListItem> items;
    if (!query.Strip(wxString::both).empty()) {
      items.push_back({ListItem::Kind::kCreate, query,
                       Tr("Use the relay \"{0}\"", query), "", 0, true});
    }
    return items;
  });
  palette.Shrink(1);
  const auto address = palette.Choose();
  if (!address) return;
  told_ = true;
  choice_.UseOwn(address->key.utf8_string());
  Follow();
}

void AwayDialog::Follow() {
  const auto state = choice_.State();
  for (auto* button : {home_, relay_, own_}) {
    button->Enable(state.possible && !state.busy);
  }
  if (told_ && !state.busy && state.error.empty()) return EndModal(wxID_OK);
  status_->SetForegroundColour(state.error.empty() ? Colours().muted
                                                   : Colours().warning);
  status_->SetLabel(state.busy ? Tr("Contacting your device…")
                    : !state.error.empty()
                        ? Utf(state.error)
                        : Tr("Now: {0}.", sync::AwayLabel(state.away)));
  status_->Wrap(Px(this, kWidth));
  FitDialog(this);
}

}  // namespace mandua::gui
