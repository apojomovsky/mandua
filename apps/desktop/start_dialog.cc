#include "desktop/start_dialog.h"

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <functional>
#include <initializer_list>

#include "mandua/sync/setup.h"

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/sketch_panel.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 480;
constexpr int kLarge = 92;

struct Choice {
  wxString name;
  DevicesChoice choice;
  Icon icon = Icon::kComputer;
};

// Fills a dialog with a question, two large answers, and others below.
void Build(wxDialog* dialog, Sketch sketch, const wxString& title,
           const wxString& text, std::initializer_list<Choice> large,
           std::initializer_list<Choice> others,
           const std::function<void(DevicesChoice)>& choose) {
  MatchTitleBar(dialog);
  // Controls created below inherit it.
  dialog->SetFont(UiFont(10));
  auto* heading = new wxStaticText(dialog, wxID_ANY, title);
  heading->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  heading->Wrap(Px(dialog, kWidth));
  auto* explanation = new wxStaticText(dialog, wxID_ANY, text);
  explanation->Wrap(Px(dialog, kWidth));
  const auto button = [&](const Choice& one) {
    auto* made = new wxButton(dialog, wxID_ANY, one.name);
    made->Bind(wxEVT_BUTTON, [choose, choice = one.choice](wxCommandEvent&) {
      choose(choice);
    });
    return made;
  };
  auto* answers = new wxBoxSizer(wxHORIZONTAL);
  wxButton* first = nullptr;
  for (const auto& one : large) {
    auto* made = button(one);
    made->SetFont(UiFont(11, wxFONTWEIGHT_BOLD));
    made->SetBitmap(IconPicture(dialog, one.icon, Colours().bright, 24), wxTOP);
    made->SetMinSize(wxSize(1, Px(dialog, kLarge)));
    answers->Add(made, 1, first == nullptr ? wxRIGHT : 0, Px(dialog, 12));
    if (first == nullptr) first = made;
  }
  auto* below = new wxBoxSizer(wxHORIZONTAL);
  for (const auto& one : others) {
    below->Add(button(one), 0, wxRIGHT, Px(dialog, 8));
  }
  below->AddStretchSpacer(1);
  below->Add(new wxButton(dialog, wxID_CANCEL, Tr("Close")));
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->SetMinSize(Px(dialog, kWidth), -1);
  column->Add(new SketchPanel(dialog, sketch), 0, wxEXPAND | wxBOTTOM,
              Px(dialog, 12));
  column->Add(heading, 0, wxBOTTOM, Px(dialog, 10));
  column->Add(explanation, 0, wxBOTTOM, Px(dialog, 18));
  column->Add(answers, 0, wxEXPAND | wxBOTTOM, Px(dialog, 20));
  column->Add(below, 0, wxEXPAND);
  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(dialog, 24));
  dialog->SetSizer(margin);
  FitDialog(dialog);
  dialog->CentreOnParent();
  first->SetFocus();
}

}  // namespace

StartDialog::StartDialog(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, Tr("Devices")) {
  Build(this, Sketch::kNotJoined, Tr(sync::kStartTitle), Tr(sync::kStartHelp),
        {{Tr("Add a Phone"), DevicesChoice::kPhone, Icon::kPhone},
         {Tr("Add a Computer"), DevicesChoice::kComputer, Icon::kComputer}},
        {{Tr("I Have a Code"), DevicesChoice::kCode},
         {Tr("Add an Always-On Device"), DevicesChoice::kAlwaysOn}},
        [this](DevicesChoice choice) {
          chosen_ = choice;
          EndModal(wxID_OK);
        });
}

DevicesChoice StartDialog::Ask() {
  return ShowModal() == wxID_OK ? chosen_ : DevicesChoice::kNothing;
}

DevicesChoice AskWhichHasNotes(wxWindow* parent) {
  wxDialog dialog(parent, wxID_ANY, Tr("Devices"));
  auto chosen = DevicesChoice::kNothing;
  Build(&dialog, Sketch::kWhichComputer, Tr(sync::kWhichTitle),
        Tr(sync::kWhichHelp),
        {{Tr("This One"), DevicesChoice::kComputer, Icon::kComputer},
         {Tr("The Other One"), DevicesChoice::kCode, Icon::kComputer}},
        {}, [&](DevicesChoice choice) {
          chosen = choice;
          dialog.EndModal(wxID_OK);
        });
  return dialog.ShowModal() == wxID_OK ? chosen : DevicesChoice::kNothing;
}

}  // namespace mandua::gui
