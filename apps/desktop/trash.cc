// The trash in the window: what is in it, and what becomes of it.

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "mandua/dates.h"
#include "mandua/note_tree.h"
#include "mandua/trash_period.h"
#include "mandua/trash_view.h"

#include "desktop/bar.h"
#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/names.h"
#include "desktop/question.h"
#include "desktop/trash_panel.h"

namespace mandua::gui {
namespace {

using Kind = TrashRow::Kind;

Icon IconOf(Kind kind) {
  switch (kind) {
    case Kind::kFolder:
      return Icon::kFolder;
    case Kind::kList:
      return Icon::kBullets;
    case Kind::kPicture:
      return Icon::kPicture;
    default:
      return Icon::kFile;
  }
}

}  // namespace

wxWindow* MainFrame::BuildTrash(wxWindow* parent) {
  trash_panel_ = new TrashPanel(parent, settings_,
                                {[this] {
                                   RestoreFromTrash();
                                 },
                                 [this] {
                                   EraseFromTrash();
                                 },
                                 [this](const wxKeyEvent& event) {
                                   if (event.GetKeyCode() == WXK_ESCAPE) {
                                     trash_list_->SetFocus();
                                     return true;
                                   }
                                   return TrashKey(event);
                                 }});
  trash_panel_->Hide();
  return trash_panel_;
}

wxWindow* MainFrame::BuildTrashSide(wxWindow* parent) {
  trash_side_ = new wxPanel(parent);
  trash_title_ =
      new Bar(trash_side_, {&Theme::sidebar, 10.5, wxFONTWEIGHT_BOLD, 30});
  trash_empty_ = new wxButton(trash_side_, wxID_ANY, Tr("Empty..."),
                              wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
  trash_empty_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    EmptyTrash();
  });
  trash_search_ = new wxTextCtrl(trash_side_, wxID_ANY, "", wxDefaultPosition,
                                 wxDefaultSize, wxTE_PROCESS_ENTER);
  trash_search_->SetHint(Tr("Search the trash"));
  NameIt(trash_search_, Tr("Search the trash"));
  trash_search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    trash_picked_.clear();
    FillTrash("");
  });
  trash_search_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    trash_list_->SetFocus();
  });
  trash_search_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_DOWN) {
      trash_list_->SetFocus();
    } else {
      event.Skip();
    }
  });
  trash_list_ = new NoteList(trash_side_, &Theme::sidebar);
  NameIt(trash_list_, Tr("Trash"));
  NoteList::Handlers handlers;
  handlers.select = [this](const ListItem&) {
    ShowTrashed();
  };
  handlers.activate = [this](const ListItem&) {
    trash_panel_->Focus();
  };
  handlers.remove = [this](const ListItem&) {
    EraseFromTrash();
  };
  handlers.menu = [this](const ListItem* item) {
    ShowTrashed();
    if (item == nullptr) return;
    menu_place_ = trash_list_->MenuPlace();
    Popup({{Tr("Restore"),
            [this] {
              RestoreFromTrash();
            }},
           {Tr("Erase..."), [this] {
              EraseFromTrash();
            }}});
  };
  handlers.pick = [this](const ListItem& item, bool through) {
    PickTrashed(item.key.utf8_string(), through);
  };
  handlers.key = [this](const wxKeyEvent& event) {
    return TrashKey(event);
  };
  trash_list_->SetHandlers(std::move(handlers));
  trash_about_ = new wxStaticText(trash_side_, wxID_ANY, "");
  const int gap = FromDIP(8);
  auto* first = new wxBoxSizer(wxHORIZONTAL);
  first->Add(trash_title_, 1, wxALIGN_CENTRE_VERTICAL);
  first->Add(trash_empty_, 0, wxALIGN_CENTRE_VERTICAL);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(first, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  sizer->Add(trash_search_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  sizer->Add(trash_list_, 1, wxEXPAND);
  sizer->Add(trash_about_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(16));
  trash_side_->SetSizer(sizer);
  trash_side_->Hide();
  return trash_side_;
}

void MainFrame::RestyleTrash() {
  const Theme& colours = Colours();
  trash_side_->SetBackgroundColour(colours.sidebar);
  trash_title_->Restyle();
  trash_title_->SetLeft(Tr("Trash"), colours.bright);
  trash_empty_->SetFont(UiFont(10));
  trash_search_->SetFont(UiFont(10.5));
  trash_list_->Restyle();
  trash_about_->SetFont(UiFont(9.5));
  trash_about_->SetForegroundColour(colours.muted);
  trash_panel_->Restyle();
  if (trash_open_) FillTrash(TrashedKey());
}

std::string MainFrame::TrashedKey() const {
  const ListItem* item = trash_list_->Current();
  return item != nullptr ? item->key.utf8_string() : std::string();
}

void MainFrame::TrashViewCommand() {
  if (trash_open_) return trash_list_->SetFocus();
  if (auto* document = Current()) document->Text().FinishDate();
  if (!documents_->SaveAll()) return;
  board_open_ = false;
  trash_open_ = true;
  trash_picked_.clear();
  trash_search_->ChangeValue("");
  ShowCurrent();
  FillTrash("");
  UpdateState();
  trash_list_->SetFocus();
}

void MainFrame::LeaveTrash() {
  if (!trash_open_) return;
  trash_open_ = false;
  ShowCurrent();
  if (auto* document = Current()) document->Focus();
}

void MainFrame::ShowTrashIcon() {
  trash_button_->SetIcon(HasTrash(root_) ? Icon::kTrash : Icon::kTrashEmpty);
  trash_button_->SetOn(trash_open_);
}

// Shows it anew, on the same thing if it is there, or else on the first.
void MainFrame::FillTrash(const std::string& key) {
  Guard([&] {
    trash_ = TrashRows(workspace_.InTrash(), Now(),
                       trash_search_->GetValue().utf8_string());
  });
  std::vector<ListItem> items;
  std::string first;
  bool there = false;
  for (const TrashRow& row : trash_) {
    ListItem item;
    item.label = Utf(row.title);
    if (row.kind == Kind::kHeading) {
      item.kind = ListItem::Kind::kHeading;
    } else {
      item.key = Utf(row.thing.id);
      item.detail = Utf(row.when);
      item.icon = trash_picked_.count(row.thing.id) != 0 ? Icon::kTasks
                                                         : IconOf(row.kind);
      if (first.empty()) first = row.thing.id;
      there = there || row.thing.id == key;
    }
    items.push_back(std::move(item));
  }
  trash_list_->SetItems(std::move(items), Utf(there ? key : first));
  trash_empty_->Show(HasTrash(root_));
  trash_about_->SetLabelText(Utf(AboutTrashDays(workspace_.TrashDays())) + " " +
                             Tr("This is the trash of this computer only."));
  trash_about_->Wrap(std::max(
      Px(this, 100), sidebar_->GetClientSize().GetWidth() - 2 * FromDIP(16)));
  trash_side_->Layout();
  ShowTrashIcon();
  ShowTrashed();
}

void MainFrame::ShowTrashed() {
  const std::string key = TrashedKey();
  TrashPanel::Content content;
  content.id = key;
  if (trash_picked_.size() > 1) {
    content.id = "picked";
    content.about = Tr("{0} selected", trash_picked_.size());
    for (const TrashRow& row : trash_) {
      if (trash_picked_.count(row.thing.id) != 0) {
        content.text += "- " + Literal(row.title) + '\n';
      }
    }
    return trash_panel_->Show(content);
  }
  const auto row =
      std::find_if(trash_.begin(), trash_.end(), [&](const TrashRow& one) {
        return !key.empty() && one.thing.id == key;
      });
  if (row == trash_.end()) {
    content.text = trash_search_->IsEmpty()
                       ? "# " + mandua::Tr("The trash is empty") + "\n\n" +
                             mandua::Tr(
                                 "Notes, folders and lists that you "
                                 "delete wait here.")
                       : mandua::Tr("No matches");
    return trash_panel_->Show(content);
  }
  for (const auto& sentence : AboutTrashed(*row)) {
    if (!content.about.empty()) {
      content.about += wxString::FromUTF8("  \xc2\xb7  ");
    }
    content.about += Utf(sentence);
  }
  content.text = ReadTrashed(root_, *row);
  // Pictures of a note are where they were for it.
  content.root = row->kind == Kind::kPicture
                     ? PathInTrash(root_, row->thing).parent_path()
                     : root_;
  content.from = row->kind == Kind::kPicture ? "picture" : row->thing.path;
  trash_panel_->Show(content);
}

void MainFrame::PickTrashed(const std::string& key, bool through) {
  if (key.empty()) return;
  if (through && !trash_anchor_.empty()) {
    bool within = false;
    for (const TrashRow& row : trash_) {
      const bool end = row.thing.id == key || row.thing.id == trash_anchor_;
      if (row.kind != Kind::kHeading && (within || end)) {
        trash_picked_.insert(row.thing.id);
      }
      if (end && key != trash_anchor_) within = !within;
    }
  } else {
    if (trash_picked_.erase(key) == 0) trash_picked_.insert(key);
    trash_anchor_ = key;
  }
  FillTrash(key);
}

bool MainFrame::TrashKey(const wxKeyEvent& event) {
  const int key = event.GetKeyCode();
  if (event.ControlDown() && key == 'A') {
    for (const TrashRow& row : trash_) {
      if (row.kind != Kind::kHeading) trash_picked_.insert(row.thing.id);
    }
    FillTrash(TrashedKey());
    return true;
  }
  if (event.HasAnyModifiers()) return false;
  switch (key) {
    case 'U':
      RestoreFromTrash();
      return true;
    case 'D':
    case WXK_DELETE:
      EraseFromTrash();
      return true;
    case 'E':
      EmptyTrash();
      return true;
    case '/':
      trash_search_->SetFocus();
      return true;
    case WXK_SPACE:
      PickTrashed(TrashedKey(), /*through=*/false);
      return true;
    case WXK_ESCAPE:
      if (trash_picked_.empty()) {
        LeaveTrash();
      } else {
        trash_picked_.clear();
        FillTrash(TrashedKey());
      }
      return true;
    default:
      return false;
  }
}

// What the commands of the trash act on: the picked things, or the shown one.
std::vector<TrashRow> MainFrame::ChosenTrash() const {
  const std::string key = TrashedKey();
  std::vector<TrashRow> chosen;
  for (const TrashRow& row : trash_) {
    if (row.kind == Kind::kHeading) continue;
    if (trash_picked_.empty() ? row.thing.id == key
                              : trash_picked_.count(row.thing.id) != 0) {
      chosen.push_back(row);
    }
  }
  return chosen;
}

// The thing to go on with once the chosen ones are gone.
std::string MainFrame::AfterChosenTrash() const {
  const auto chosen = ChosenTrash();
  std::string after;
  bool passed = false;
  for (const TrashRow& row : trash_) {
    if (row.kind == Kind::kHeading) continue;
    const bool gone =
        std::any_of(chosen.begin(), chosen.end(), [&](const TrashRow& one) {
          return one.thing.id == row.thing.id;
        });
    if (gone) {
      passed = true;
    } else {
      after = row.thing.id;
      if (passed) break;
    }
  }
  return after;
}

void MainFrame::RestoreFromTrash() {
  const auto chosen = ChosenTrash();
  if (chosen.empty()) return;
  const std::string after = AfterChosenTrash();
  std::size_t count = 0;
  wxString message;
  std::string open;
  Guard([&] {
    for (const TrashRow& row : chosen) {
      const auto restored = workspace_.RestoreTrashed(row.thing.id);
      message = Utf(AboutRestored(row.thing, restored));
      if (!restored) continue;
      ++count;
      RevealPath(collapsed_, restored->path);
      if (row.kind == Kind::kNote) open = restored->path;
    }
  });
  if (count > 1) message = Tr("Restored {0}", Utf(ThingCount(count)));
  trash_picked_.clear();
  RefreshSidebar();
  FillTrash(after);
  trash_list_->SetFocus();
  // Otherwise the reason why it failed is there.
  if (message.empty()) return;
  if (count != 1 || open.empty()) return Report(message);
  Offer(message, Tr("Open"), [this, open] {
    if (auto* document = OpenNote(open)) document->Focus();
  });
}

void MainFrame::EraseTrashed(const std::vector<TrashRow>& things,
                             const Question::Words& words) {
  if (things.empty()) return;
  const std::string after = AfterChosenTrash();
  if (!Question(this, "Mandu'a", words).Ask()) return trash_list_->SetFocus();
  std::size_t erased = 0;
  bool failed = true;
  Guard([&] {
    for (const TrashRow& row : things) {
      erased += workspace_.EraseTrashed(row.thing.id) ? 1 : 0;
    }
    failed = false;
  });
  trash_picked_.clear();
  FillTrash(after);
  trash_list_->SetFocus();
  if (!failed) {
    Report(Tr("Erased from this computer: {0}", Utf(ThingCount(erased))));
  }
}

void MainFrame::EraseFromTrash() {
  const auto chosen = ChosenTrash();
  if (chosen.empty()) return;
  const bool one = chosen.size() == 1;
  EraseTrashed(chosen,
               {one ? Tr("Erase \"{0}\"?", Utf(chosen[0].title))
                    : Tr("Erase {0}?", Utf(ThingCount(chosen.size()))),
                (one ? Tr("It cannot be restored on this computer.")
                     : Tr("They cannot be restored on this computer.")) +
                    " " + Tr("Other devices keep their own trash."),
                Tr("&Erase"), Tr("&Cancel")});
}

void MainFrame::EmptyTrash() {
  std::vector<TrashRow> all;
  Guard([&] {
    all = TrashRows(workspace_.InTrash(), Now());
  });
  all.erase(std::remove_if(all.begin(), all.end(),
                           [](const TrashRow& row) {
                             return row.kind == Kind::kHeading;
                           }),
            all.end());
  EraseTrashed(all, {Tr("Empty the trash?"),
                     Tr("It holds {0}. They cannot be restored on this "
                        "computer.",
                        Utf(ThingCount(all.size()))) +
                         " " + Tr("Other devices keep their own trash."),
                     Tr("&Erase All"), Tr("&Cancel")});
}

}  // namespace mandua::gui
