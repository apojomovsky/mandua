#include "desktop/main_frame.h"

#include <wx/datetime.h>
#include <wx/dcbuffer.h>
#include <wx/dirdlg.h>
#include <wx/display.h>
#include <wx/eventfilter.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/utils.h>
#include <wx/weakref.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

#include "mandua/files.h"
#include "mandua/markdown.h"
#include "mandua/note_order.h"
#include "mandua/note_search.h"
#include "mandua/note_tree.h"
#include "mandua/note_versions.h"
#include "mandua/notes_folder.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/setup.h"
#include "mandua/text.h"

#include "desktop/away_dialog.h"
#include "desktop/board_panel.h"
#include "desktop/computer_dialog.h"
#include "desktop/devices_dialog.h"
#include "desktop/empty_panel.h"
#include "desktop/language.h"
#include "desktop/logo.h"
#include "desktop/names.h"
#include "desktop/notes_place.h"
#include "desktop/palette.h"
#include "desktop/phone_dialog.h"
#include "desktop/popup.h"
#include "desktop/question.h"
#include "desktop/server_dialog.h"
#include "desktop/start_dialog.h"
#include "desktop/sync_dialog.h"
#include "desktop/system_look.h"
#include "desktop/theme.h"
#include "desktop/trash_panel.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace mandua::gui {
namespace {

// Completes a report with the notes whose links were rewritten.
wxString Relinked(std::size_t notes) {
  if (notes == 0) return {};
  return Tr(", updated links in {0}", Trn(notes, "{0} note", "{0} notes"));
}

bool Discards(wxWindow* window) {
  return Question(window, "Mandu'a",
                  {Tr("Your last edits could not be saved. Discard them?"), "",
                   Tr("&Discard"), Tr("&Keep Editing")})
      .Ask();
}

// Turns Ctrl+scroll anywhere in a window into zoom steps. The editor would
// otherwise zoom only its own text.
class ZoomWheel : public wxEventFilter {
 public:
  ZoomWheel(wxWindow* window, std::function<void(int)> zoom)
      : window_(window), zoom_(std::move(zoom)) {
    wxEvtHandler::AddFilter(this);
  }
  ~ZoomWheel() override { wxEvtHandler::RemoveFilter(this); }

  int FilterEvent(wxEvent& event) override {
    if (event.GetEventType() != wxEVT_MOUSEWHEEL) return Event_Skip;
    const auto& wheel = static_cast<const wxMouseEvent&>(event);
    auto* source = wxDynamicCast(event.GetEventObject(), wxWindow);
    if (!wheel.ControlDown() ||
        wheel.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL || source == nullptr ||
        wxGetTopLevelParent(source) != window_) {
      return Event_Skip;
    }
    // Touchpads report fractions of a step.
    turned_ += wheel.GetWheelRotation();
    const int steps = turned_ / wheel.GetWheelDelta();
    turned_ -= steps * wheel.GetWheelDelta();
    // The window that got the event may be restyled.
    if (steps != 0) {
      window_->CallAfter([zoom = zoom_, steps] {
        zoom(steps);
      });
    }
    return Event_Processed;
  }

 private:
  wxWindow* window_;
  std::function<void(int)> zoom_;
  int turned_ = 0;
};

// The sidebar divider, which shows as a gap before the sheet.
class Splitter : public wxSplitterWindow {
 public:
  explicit Splitter(wxWindow* parent)
      : wxSplitterWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                         wxSP_LIVE_UPDATE | wxSP_NOBORDER) {}

 protected:
  void DrawSash(wxDC& dc) override {
    if (!IsSplit()) return;
    const wxRect sash(GetSashPosition(), 0, GetSashSize(),
                      GetClientSize().GetHeight());
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(Colours().sidebar));
    dc.DrawRectangle(sash);
  }
};

// How long news stay, and between updates of how long ago the last
// synchronization was.
constexpr int kClockPause = 10000;

}  // namespace

MainFrame::MainFrame(const std::filesystem::path& root, Open open)
    : wxFrame(nullptr, wxID_ANY, "Mandu'a"),
      root_(root),
      open_(std::move(open)),
      workspace_(root),
      settings_(LoadSettings(root)),
      board_(workspace_),
      collapsed_(FoldedFolders(root)),
      day_(Now().day),
      autosave_(this),
      recount_(this),
      clock_(this),
      trash_check_(root_),
      visits_(root) {
  ResolveTheme(settings_, SystemIsLight());
  // Not while it is being told, as this makes everything again.
  OnSystemLook([frame = wxWeakRef<MainFrame>(this)] {
    if (frame) frame->CallAfter(&MainFrame::FollowSystem);
  });
  ApplyTheme(settings_);
  SetMinSize(FromDIP(wxSize(640, 400)));
  const wxSize usual = FromDIP(wxSize(1200, 780));
  const wxSize screen = wxDisplay(this).GetClientArea().GetSize();
  fits_ = usual.x <= screen.x && usual.y <= screen.y;
  // What it goes back to from the whole screen has to fit, too.
  SetSize(fits_ ? usual : wxSize(screen.x * 9 / 10, screen.y * 9 / 10));
  SetIcons(LogoIcons());
  BuildMenus();
  std::vector<TopRow::Button> buttons;
  for (const auto& [icon, id] :
       {std::pair(Icon::kPanelLeft, CommandId::kToggleSidebar),
        std::pair(Icon::kPanelRight, CommandId::kBacklinks)}) {
    buttons.push_back({icon, Hint(id), [this, id = id] {
                         Run(CommandOf(id));
                       }});
  }
  std::vector<TopRow::Place> places;
  for (const auto& [icon, id] :
       {std::pair(Icon::kHome, CommandId::kHome),
        std::pair(Icon::kFile, CommandId::kNotes),
        std::pair(Icon::kTasks, CommandId::kTaskLists)}) {
    places.push_back({icon, Tr(CommandTitle(id)), Hint(id), [this, id = id] {
                        // Its key goes back, but not a click on where one is.
                        if (id == CommandId::kTaskLists && board_open_ &&
                            !HomeOpen()) {
                          return board_panel_->Focus();
                        }
                        Run(CommandOf(id));
                      }});
  }
  top_ = std::make_unique<TopRow>(
      this, std::move(places), std::move(buttons),
      !settings_.system_title_bar && TopRow::FitsTitleBar());

  splitter_ = new Splitter(this);
  splitter_->SetSashGravity(0);
  sidebar_ = BuildSidebar(splitter_);
  content_ = BuildContent(splitter_);
  splitter_->SplitVertically(sidebar_, content_,
                             Px(this, settings_.sidebar_width));
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  if (auto* row = top_->Window()) sizer->Add(row, 0, wxEXPAND);
  sizer->Add(splitter_, 1, wxEXPAND);
  SetSizer(sizer);
  if (!settings_.sidebar_visible) splitter_->Unsplit(sidebar_);
  LayoutContent();

  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    top_->Fit();
  });
  Bind(wxEVT_CHAR_HOOK, &MainFrame::HandleShortcut, this);
  Bind(wxEVT_CLOSE_WINDOW, &MainFrame::HandleClose, this);
  Bind(
      wxEVT_TIMER,
      [this](wxTimerEvent&) {
        saving_pause_.Passed();
        documents_->SaveAll();
        Guard([this] {
          RefreshBacklinks();
        });
        RefreshBoard();
      },
      autosave_.GetId());
  Bind(
      wxEVT_TIMER,
      [this](wxTimerEvent&) {
        Recount();
      },
      recount_.GetId());
  Bind(
      wxEVT_TIMER,
      [this](wxTimerEvent&) {
        if (!passing_.empty() && message_ == passing_) {
          message_.clear();
          UpdateState();
        }
        passing_.clear();
        ShowConnection();
        trash_check_.Tick();
        // The first note may be from a moment ago.
        KeepNotesFolder(root_);
        AskSystem();
        if (reload_later_) ReloadExternalChanges();
        if (Now().day != day_) RefreshBoard();
      },
      clock_.GetId());
  Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
    if (!IsBeingDeleted()) {
      if (event.GetActive()) {
        ReloadExternalChanges();
#ifndef __WXGTK__
        FollowSystem();
#endif
      } else {
        documents_->SaveAll();
        SaveLayout();
      }
    }
    event.Skip();
  });

  documents_->SetHandlers(
      {[this] {
         // Another note was asked for, unless none was.
         if (documents_->Current() != nullptr && (board_open_ || trash_open_) &&
             !adopting_) {
           return LeaveBoard();
         }
         ShowCurrent();
       },
       [this] {
         UpdateState();
       },
       [this] {
         autosave_.StartOnce(saving_pause_.Typed(settings_.autosave_ms));
         // Counting words reads the whole note, so it waits for a pause.
         recount_.StartOnce(150);
         message_.clear();
       },
       [this](const std::string& id, const std::string& copy) {
         notice_ = Tr("Another program changed {0}. What you wrote is in {1}",
                      Utf(id), Utf(copy)) +
                   " " + Tr("(Esc to dismiss)");
         taken_.clear();
         Report("");
         RefreshSidebar();
       },
       [this](const std::string& id) {
         // The lines found may be elsewhere now, or gone.
         if (!Searched().empty()) {
           CallAfter([this] {
             Guard([this] {
               if (const auto query = Searched(); !query.empty()) {
                 ShowNotes(query);
               }
             });
           });
           return;
         }
         // By date it goes to its place, once.
         if (listed_.dated && listed_.saved != id) {
           CallAfter([this, id] {
             Guard([&] {
               RefreshSidebar();
             });
             listed_.saved = id;
           });
         }
       },
       [this] {
         trouble_ = Utf(documents_->Trouble());
         if (trouble_.empty()) {
           // Whatever else failed meanwhile failed for the same.
           message_.clear();
           return UpdateState();
         }
         autosave_.StartOnce(kSaveAgainMilliseconds);
         UpdateState();
       },
       [this](const Due& next) {
         // Typing it cleared the last message.
         Report(Utf(ComesAgain(next, Now())));
       },
       [this](Document& document) {
         documents_->Close(document);
       },
       [this](const TypedCommand& command) {
         RunTyped(command);
       },
       [this](Document& document) {
         TabMenu(document);
       },
       [this](Document& document) {
         EditorMenu(document);
       },
       [this](Document& document, const std::string& target) {
         Guard([&] {
           Follow(document, target);
         });
       },
       [this](Document& document) {
         ReaderMenu(document);
       },
       [this](Document& document) {
         return PasteAttachment(document);
       },
       [this](Document& document, const wxArrayString& files) {
         AttachFiles(document, files);
       },
       [this] {
         tree_->Mark(std::nullopt);
       },
       [this](bool side) {
         Guard([&] {
           side ? SidePreviewCommand() : PreviewCommand();
         });
       },
       [this](Document&, bool keep) {
         Guard([this, keep] {
           keep ? KeepVersionCommand() : OtherVersionCommand();
         });
       },
       [this] {
         Guard([this] {
           SetDateCommand();
         });
       },
       [this](Document& document, std::size_t at) {
         Guard([this, &document, at] {
           EditTable(document, at);
         });
       },
       [this] {
         Guard([this] {
           InsertFileCommand();
         });
       }});

  wheel_ = std::make_unique<ZoomWheel>(this, [this](int steps) {
    SetZoom(settings_.zoom + steps);
  });
  ApplyAppearance();
  Guard([this] {
    documents_->Restore(LoadSession(root_));
    const auto ids = workspace_.Notes();
    if (Current() == nullptr && !ids.empty()) {
      documents_->Open(ids.front(), /*preview=*/true);
    }
    RefreshSidebar();
  });
  ShowCurrent();
  if (settings_.start_home) HomeCommand();
  Centre();
  if (settings_.maximized || !fits_) Maximize();
  // The session may end without closing the window.
  Bind(wxEVT_MAXIMIZE, [this](wxMaximizeEvent& event) {
    event.Skip();
    KeepMaximized(true);
  });
  StartSync();
}

void MainFrame::StartSync() {
  ReadServer();
  ShowConnection();
  sync_ = std::make_unique<sync::AutoSync>(
      sync::DeviceJob(root_),
      [this](const sync::AutoStatus& status) {
        // Called on the background thread.
        CallAfter([this, status] {
          ShowSync(status);
        });
      },
      settings_.auto_sync);
  workspace_.OnChange([this] {
    sync_->Changed();
  });
}

void MainFrame::ShowSync(const sync::AutoStatus& status) {
  // The window is closing.
  if (!sync_) return;
  if (sync_dialog_ != nullptr) sync_dialog_->ShowProgress(status);
  // Only more of the run already shown.
  if (status.progress) return;
  connection_ = status;
  ReadServer();
  const auto news = news_.Read(status);
  removals_.insert(removals_.end(), news.removals.begin(), news.removals.end());
  if (sync::ChangedLocalFiles(status.report)) ReloadExternalChanges();
  if (!news.notice.empty()) {
    notice_ = Utf(news.notice);
    taken_.clear();
  }
  if (!news.text.empty() || !news.notice.empty()) {
    Report(Utf(news.text), news.warning);
    passing_ = news.warning ? wxString() : message_;
  }
  // From now, so that the message stays as long as it should.
  clock_.Start(kClockPause);
  ShowConnection();
  UpdateState();
}

// Once the notes that another device deleted closed.
void MainFrame::TellTaken() {
  const auto closed = std::exchange(closed_, {});
  const auto taken = sync::TakenAway(std::exchange(removals_, {}), closed);
  if (!taken) return;
  notice_ = Utf(taken->text) + " " + Tr("(Esc to dismiss)");
  taken_ = taken->deletions;
  status_->OnLinkClick([this] {
    Guard([this] {
      RestoreTaken();
    });
  });
  Report("");
}

void MainFrame::RestoreTaken() {
  notice_.clear();
  std::optional<Restored> last;
  for (const auto& deletion : std::exchange(taken_, {})) {
    if (auto restored = workspace_.RestoreTrashed(deletion)) {
      last = std::move(restored);
      documents_->Open(last->path, /*preview=*/false);
    }
  }
  RefreshSidebar();
  Report(last ? Tr("Restored {0}", Utf(last->path))
              : Tr("It is no longer in the trash"));
}

// Setting up may have changed it, so it is read again after every run.
void MainFrame::ReadServer() {
  try {
    const auto config = sync::LoadConfig(root_);
    server_ = config ? Utf(config->server.url) : wxString();
  } catch (const std::exception&) {
    server_ = Tr("the always-on device");
  }
}

void MainFrame::ShowConnection() {
  TellTray();
  const Theme& colours = Colours();
  Bar::Item item;
  // In the corner while there is no sidebar.
  const auto show = [this](Bar::Item&& shown) {
    status_->SetItem(splitter_->IsSplit() ? std::nullopt
                                          : std::optional(shown));
    foot_->SetItem(std::move(shown));
    // The two go together.
    if (corner_settings_->IsShown() == splitter_->IsSplit()) {
      corner_settings_->Show(!splitter_->IsSplit());
      sheet_->Layout();
    }
  };
  const wxString path = Utf(ShortPath(HostPath(root_, {})));
  // The usual folder needs no mention, except for who asks.
  const wxString folder = IsNotesFolder(root_) ? wxString() : path + "    ";
  if (server_.empty()) {
    item.colour = colours.muted;
    item.text = Tr("Only on this computer");
    item.more = folder;
    item.hint =
        Tr("These notes are not on any other device\nClick to connect one");
    item.hint += "\n" + Tr("Notes in {0}", path);
    return show(std::move(item));
  }
  item.colour = colours.muted;
  item.text = Utf(sync::StatusLabel(connection_, settings_.auto_sync,
                                    std::chrono::system_clock::now()));
  item.hint = server_;
  switch (connection_.state) {
    case sync::AutoState::kSyncing:
      item.hint = Tr("Synchronizing with {0}", server_);
      item.colour = colours.accent;
      break;
    case sync::AutoState::kFailed:
      item.hint += "\n" + Utf(connection_.error);
      item.colour = colours.warning;
      break;
    case sync::AutoState::kIdle:
      if (CountTrouble(connection_.report) > 0) {
        item.colour = colours.warning;
      } else if (connection_.unsent) {
        item.colour = colours.accent;
      } else if (settings_.auto_sync) {
        item.hint = Tr("Connected to {0}", server_);
        item.colour = colours.good;
      }
      break;
    case sync::AutoState::kOff:
      item.text = settings_.auto_sync ? Tr("Connecting") : Tr("Auto sync off");
      break;
  }
  if (connection_.synced_at) {
    const wxDateTime at(
        std::chrono::system_clock::to_time_t(*connection_.synced_at));
    item.hint += "\n" + Tr("Last synchronized at {0}", at.FormatISOTime());
  }
  if (connection_.state != sync::AutoState::kSyncing) {
    const bool wrong = connection_.state == sync::AutoState::kFailed ||
                       CountTrouble(connection_.report) > 0;
    item.hint += "\n" + (wrong ? Tr("Click to see what to do")
                               : Tr("Click to synchronize now"));
  }
  item.hint += "\n" + Tr("Notes in {0}", path);
  item.more = folder;
  show(std::move(item));
}

void MainFrame::AskState() {
  documents_->SaveAll();
  const auto trouble =
      server_.empty()
          ? std::nullopt
          : sync::Explain(root_, connection_, std::chrono::system_clock::now());
  if (!trouble) return SyncCommand();
  std::string details;
  const auto add = [&details](const std::string& paragraph) {
    if (paragraph.empty()) return;
    if (!details.empty()) details += "\n\n";
    details += paragraph;
  };
  // As many as a small window has room for.
  constexpr std::size_t most = 5;
  for (std::size_t i = 0; i < std::min(most, trouble->files.size()); ++i) {
    const auto& file = trouble->files[i];
    add(file.path + (file.path.empty() ? "" : "\n") + file.reason);
  }
  if (trouble->files.size() > most) {
    add(mandua::Tr("And {0} more.", trouble->files.size() - most));
  }
  for (const auto& paragraph : trouble->text) add(paragraph);
  add(trouble->last);
  const bool mend = Question(this, Utf(trouble->title),
                             {Utf(trouble->title), Utf(details),
                              Utf(trouble->button), Tr("Close")},
                             /*harmless=*/true)
                        .Ask();
  // What is typed next goes to the note.
  if (auto* document = Current()) document->Focus();
  if (!mend) return;
  if (trouble->action == sync::Trouble::Action::kConnect) {
    return ShowDevices(this);
  }
  RequestSync();
}

void MainFrame::SyncCommand() {
  documents_->SaveAll();
  if (connection_.refused || !sync::DeviceJob(root_).ready()) {
    ShowDevices(this);
    return;
  }
  RequestSync();
}

// Each of these returns whether to go on to the list of devices.
bool MainFrame::GiveCode(wxWindow* parent) {
  const auto configured = [this] {
    RequestSync();
  };
  int end = wxID_RETRY;
  // Until a code serves.
  while (true) {
    SyncDialog dialog(parent, root_, configured);
    sync_dialog_ = &dialog;
    end = dialog.ShowModal();
    sync_dialog_ = nullptr;
    if (end != wxID_FORWARD) break;
    end = ComputerDialog(parent, root_, dialog.ShortCode(), configured)
              .ShowModal();
    if (end == wxID_OK) AskAboutAway(parent);
    if (end != wxID_RETRY) return end == wxID_OK;
  }
  if (end != wxID_RETRY) return end == wxID_OK;
  if (!Question(parent, Tr("Begin Again"),
                {Tr(sync::kAnewTitle), Tr(sync::kAnewHelp), Tr("Begin Again"),
                 Tr("Back")})
           .Ask()) {
    return true;
  }
  return ConnectPhone(parent, PhoneDialog::Purpose::kAnew);
}

void MainFrame::AskAboutAway(wxWindow* parent) {
  if (sync::AsksAboutAway(root_)) AwayDialog(parent, root_).ShowModal();
}

bool MainFrame::ConnectPhone(wxWindow* parent, PhoneDialog::Purpose purpose) {
  const int end = PhoneDialog(
                      parent, root_,
                      [this] {
                        RequestSync();
                      },
                      purpose)
                      .ShowModal();
  // If it served the notes meanwhile, this goes on with it.
  if (sync::DeviceJob(root_).ready()) RequestSync();
  if (end == wxID_OK) AskAboutAway(parent);
  return end == wxID_OK;
}

bool MainFrame::AddComputer(wxWindow* parent) {
  if (sync::MustConnect(root_)) {
    const auto which = AskWhichHasNotes(parent);
    if (which == DevicesChoice::kNothing) return true;
    if (which == DevicesChoice::kCode) return GiveCode(parent);
  }
  return ConnectPhone(parent, PhoneDialog::Purpose::kComputer);
}

bool MainFrame::SetUpServer(wxWindow* parent, sync::ServerPurpose purpose) {
  // Otherwise one is installed by hand, and prints a code.
  if (!sync::ServerSetup::IsPossible()) return GiveCode(parent);
  if (!server_setup_) {
    server_setup_ = std::make_unique<sync::ServerSetup>(
        root_,
        [this] {
          // Called on another thread.
          CallAfter([this] {
            FollowServer();
          });
        },
        sync::KdfCost(), sync::ServerSetupOptions(), purpose);
  }
  ServerDialog dialog(parent, root_, *server_setup_);
  server_dialog_ = &dialog;
  const int end = dialog.ShowModal();
  server_dialog_ = nullptr;
  if (!server_setup_->State().busy) server_setup_.reset();
  if (end == wxID_RETRY) return GiveCode(parent);
  if (end == wxID_OK) AskAboutAway(parent);
  return true;
}

void MainFrame::FollowServer() {
  if (!server_setup_) return;
  // This computer stops serving the notes at once.
  if (server_setup_->State().step == sync::ServerStep::kDone) RequestSync();
  if (server_dialog_ != nullptr) return server_dialog_->Follow();
  // If it failed, it is told when its window is opened again.
  if (server_setup_->State().step == sync::ServerStep::kDone) {
    server_setup_.reset();
  }
}

void MainFrame::ShowDevices(wxWindow* parent) {
  documents_->SaveAll();
  // Each thing leads back to where it was asked for.
  for (bool go_on = true; go_on;) {
    // It was removed, or has to give a code or the passphrase of before.
    if (sync::MustConnect(root_) && sync::DeviceJob(root_).ready()) {
      go_on = GiveCode(parent);
      continue;
    }
    const auto choice = sync::MustConnect(root_)
                            ? StartDialog(parent).Ask()
                            : DevicesDialog(parent, root_).ShowThem();
    switch (choice) {
      case DevicesChoice::kNothing:
        go_on = false;
        break;
      case DevicesChoice::kPhone:
        ConnectPhone(parent, PhoneDialog::Purpose::kPhone);
        break;
      case DevicesChoice::kComputer:
        AddComputer(parent);
        break;
      case DevicesChoice::kCode:
        GiveCode(parent);
        break;
      case DevicesChoice::kAlwaysOn:
        SetUpServer(parent, sync::ServerPurpose::kSetUp);
        break;
      case DevicesChoice::kLeft:
        go_on = false;
        RequestSync();
        notice_ = Tr(sync::kDeparted) + " " + Tr("(Esc to dismiss)");
        Report("");
        break;
      case DevicesChoice::kUpdate:
        SetUpServer(parent, sync::ServerPurpose::kUpdate);
        break;
    }
  }
  SaveSettings(root_, settings_);
  RefreshBoard();
}

void MainFrame::StartHere() {
  settings_.started_fresh = true;
  Guard([this] {
    SaveSettings(root_, settings_);
  });
  RefreshBoard();
}

void MainFrame::ChooseFolder() {
  Guard([this] {
    // Its notes would be left behind.
    if (!documents_->SaveAll()) return;
    if (const auto folder = AskForFolder(this)) open_(*folder);
  });
}

void MainFrame::RequestSync() {
  news_.Ask();
  Report(Tr("Syncing…"));
  sync_->Request();
}

wxWindow* MainFrame::BuildSidebar(wxWindow* parent) {
  auto* whole = new wxPanel(parent);
  notes_side_ = new wxPanel(whole);
  auto* panel = notes_side_;
  search_ = new wxTextCtrl(panel, wxID_ANY, "", wxDefaultPosition,
                           wxDefaultSize, wxTE_PROCESS_ENTER);
  search_->SetHint(Tr("Search notes"));
  NameIt(search_, Tr("Search notes"));
  search_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    Guard([this] {
      // The one on top, by value as opening it lists them again.
      const ListItem* first = Searched().empty() ? nullptr : tree_->First();
      if (first != nullptr) OpenRow(ListItem(*first), /*preview=*/false);
    });
  });
  search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    Guard([this] {
      SearchTyped();
    });
  });
  search_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_DOWN) {
      // Results are gone through from the first.
      if (!Searched().empty()) tree_->Deselect();
      tree_->SetFocus();
      tree_->Move(1);
    } else {
      event.Skip();
    }
  });

  tree_ = new NoteList(panel, &Theme::sidebar);
  NameIt(tree_, Tr("Notes"));
  tree_->SetHandlers({[this](const ListItem& item) {
                        if (item.kind != ListItem::Kind::kNote) return;
                        OpenRow(item, /*preview=*/true);
                      },
                      [this](const ListItem& item) {
                        Activate(item);
                      },
                      [this](const ListItem& item) {
                        RemoveRow(item);
                      },
                      [this](const ListItem* item) {
                        menu_place_ = tree_->MenuPlace();
                        SidebarMenu(item);
                      },
                      [this](const ListItem& item, const wxPoint& point) {
                        DragRow(item, point);
                      },
                      [this](const ListItem& item, const wxPoint& point) {
                        DropRow(item, point);
                      },
                      [this] {
                        tree_->Mark(std::nullopt);
                        documents_->EndDrag();
                      },
                      nullptr,
                      [this](const wxKeyEvent& event) {
                        if (event.GetKeyCode() != 'O' || event.HasModifiers()) {
                          return false;
                        }
                        Run(CommandOf(CommandId::kSortNotes));
                        return true;
                      },
                      [this](const ListItem& item) {
                        Guard([&] {
                          collapsed_.erase(item.key.utf8_string());
                          RefreshSidebar();
                        });
                      }});
  tree_->AllowSeveral();
  // What waited not to move under the hand.
  const auto settle = [this](wxEvent& event) {
    event.Skip();
    if (!listed_.waits) return;
    CallAfter([this] {
      if (!listed_.waits || HandInTree()) return;
      Guard([this] {
        RefreshSidebar();
      });
    });
  };
  tree_->Bind(wxEVT_LEAVE_WINDOW, settle);
  tree_->Bind(wxEVT_KILL_FOCUS, settle);

  foot_ = new Bar(whole, {&Theme::sidebar, 9.5, wxFONTWEIGHT_NORMAL, 36,
                          /*leading=*/true});
  foot_->OnItemClick([this] {
    Guard([this] {
      AskState();
    });
  });

  const auto tool = [&](wxWindow* parent_side, wxSizer* sizer, Icon icon,
                        CommandId id) {
    auto* button = new IconButton(parent_side, icon, Hint(id), [this, id] {
      Run(CommandOf(id));
    });
    sizer->Add(button, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(2));
    tools_.push_back(button);
  };
  const int gap = FromDIP(8);
  auto* first = new wxBoxSizer(wxHORIZONTAL);
  first->Add(search_, 1, wxRIGHT, FromDIP(4));
  tool(panel, first, Icon::kSort, CommandId::kSortNotes);
  sort_button_ = tools_.back();
  tool(panel, first, Icon::kFolderPlus, CommandId::kNewFolder);
  tool(panel, first, Icon::kFilePlus, CommandId::kNewNote);
  auto* last = new wxBoxSizer(wxHORIZONTAL);
  last->Add(foot_, 1);
  tool(whole, last, Icon::kTrashEmpty, CommandId::kTrashView);
  trash_button_ = tools_.back();
  tool(whole, last, Icon::kSettings, CommandId::kSettings);
  auto* notes = new wxBoxSizer(wxVERTICAL);
  notes->Add(first, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  notes->Add(tree_, 1, wxEXPAND);
  panel->SetSizer(notes);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(notes_side_, 1, wxEXPAND);
  sizer->Add(BuildLists(whole), 1, wxEXPAND);
  sizer->Add(BuildTrashSide(whole), 1, wxEXPAND);
  sizer->Add(last, 0, wxEXPAND | wxRIGHT, gap);
  whole->SetSizer(sizer);
  return whole;
}

wxWindow* MainFrame::BuildContent(wxWindow* parent) {
  auto* desk = new wxPanel(parent);
  sheet_ = new Sheet(desk);
  auto* panel = sheet_;
  documents_ = new Documents(panel, workspace_, settings_);
  empty_ = BuildEmptyState(panel);
  auto* board = BuildBoard(panel);
  auto* trash = BuildTrash(panel);
  status_ = new Bar(panel, {&Theme::surface, 9.5, wxFONTWEIGHT_NORMAL, 28});

  status_->OnItemClick([this] {
    Guard([this] {
      AskState();
    });
  });

  find_bar_ = new FindBar(panel, {[this](bool forward, bool typed) {
                                    // Typing refines the match instead of going
                                    // to the next one.
                                    if (auto* document = Current();
                                        typed && document != nullptr) {
                                      document->Text().SetEmptySelection(
                                          document->Text().GetSelectionStart());
                                    }
                                    Find(forward);
                                  },
                                  [this](bool all) {
                                    Replace(all);
                                  },
                                  [this] {
                                    CloseFind();
                                  }});

  auto* body = new wxBoxSizer(wxVERTICAL);
  body->Add(documents_, 1, wxEXPAND);
  body->Add(empty_, 1, wxEXPAND);
  body->Add(board, 1, wxEXPAND);
  body->Add(trash, 1, wxEXPAND);
  body->Add(find_bar_, 0, wxEXPAND);
  auto* foot = new wxBoxSizer(wxHORIZONTAL);
  foot->Add(status_, 1);
  corner_settings_ = new IconButton(panel, Icon::kSettings,
                                    Hint(CommandId::kSettings), [this] {
                                      Run(CommandOf(CommandId::kSettings));
                                    });
  corner_settings_->SetGround(&Theme::surface);
  tools_.push_back(corner_settings_);
  foot->Add(corner_settings_, 0, wxRIGHT, FromDIP(12));
  body->Add(foot, 0, wxEXPAND);
  sheet_->SetContent(body);
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  margin_ = row->AddSpacer(FromDIP(8));
  margin_->Show(false);
  row->Add(sheet_, 1, wxEXPAND | wxRIGHT | wxBOTTOM, FromDIP(8));
  row->Add(BuildBacklinks(desk), 0, wxEXPAND);
  desk->SetSizer(row);
  return desk;
}

wxWindow* MainFrame::BuildBacklinks(wxWindow* parent) {
  backlinks_ = new wxPanel(parent);
  backlinks_title_ =
      new Bar(backlinks_, {&Theme::sidebar, 10.5, wxFONTWEIGHT_BOLD, 36});
  backlink_list_ = new NoteList(backlinks_, &Theme::sidebar);
  NameIt(backlink_list_, Tr("Backlinks"));
  NoteList::Handlers handlers;
  handlers.activate = [this](const ListItem& item) {
    if (item.key.empty()) return;
    // By value, as opening it changes the list.
    const std::size_t line = item.number;
    auto* document = OpenNote(item.key.utf8_string());
    if (document == nullptr || line == 0) return;
    documents_->GoTo(*document, StartOfLine(document->Text().Bytes(), line));
  };
  backlink_list_->SetHandlers(std::move(handlers));
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(backlinks_title_, 0, wxEXPAND);
  sizer->Add(backlink_list_, 1, wxEXPAND);
  backlinks_->SetSizer(sizer);
  backlinks_->Hide();
  return backlinks_;
}

void MainFrame::RefreshBacklinks() {
  auto* document = Current();
  const bool show = settings_.backlinks && document != nullptr;
  if (backlinks_->IsShown() != show) {
    backlinks_->Show(show);
    LayoutContent();
  }
  if (!show) return;
  const auto links = workspace_.Backlinks(document->Id());
  std::vector<ListItem> items;
  std::string previous;
  for (const auto& link : links) {
    if (link.id != previous) {
      const auto slash = link.id.find_last_of('/');
      ListItem note;
      note.key = Utf(link.id);
      note.label = Utf(link.id.substr(slash + 1));
      if (slash != std::string::npos) {
        note.detail = Utf(link.id.substr(0, slash));
      }
      items.push_back(std::move(note));
      previous = link.id;
    }
    ListItem line;
    line.key = Utf(link.id);
    // Files that are not UTF-8 have no line to quote.
    line.label = Utf(link.text).Strip(wxString::both);
    line.depth = 1;
    line.number = link.line;
    items.push_back(std::move(line));
  }
  if (items.empty()) {
    ListItem none;
    none.label = Tr("No links to this note");
    items.push_back(std::move(none));
  }
  backlinks_title_->SetRight(wxString::Format("%zu", links.size()),
                             Colours().muted);
  backlink_list_->SetItems(std::move(items), "");
}

wxWindow* MainFrame::BuildEmptyState(wxWindow* parent) {
  const auto offer = [this](const wxString& label, CommandId id) {
    const Command& command = CommandOf(id);
    return EmptyPanel::Offer{label, command.Shortcut(), [this, &command] {
                               Run(command);
                             }};
  };
  std::vector<EmptyPanel::Offer> offers{
      offer(Tr("New Note"), CommandId::kNewNote),
      offer(Tr("Open a Note"), CommandId::kQuickOpen),
      offer(Tr("Reopen Closed Tab"), CommandId::kReopen)};
  offers.back().possible = [this] {
    return documents_->CanReopen();
  };
  return new EmptyPanel(parent, std::move(offers));
}

void MainFrame::ApplyAppearance() {
  // Panels keep their proportions, so their width follows the zoom.
  const bool resize = IsShown() && splitter_->IsSplit();
  const int width = resize ? Dip(this, splitter_->GetSashPosition()) : 0;
  ApplyTheme(settings_);
  splitter_->SetMinimumPaneSize(Px(this, 180));
  if (resize) splitter_->SetSashPosition(Px(this, width));
  backlinks_->SetMinSize(wxSize(Px(this, 260), -1));
  const Theme& colours = Colours();
  SetBackgroundColour(colours.sidebar);
  splitter_->SetBackgroundColour(colours.sidebar);
  sidebar_->SetBackgroundColour(colours.sidebar);
  content_->SetBackgroundColour(colours.sidebar);
  sheet_->Restyle();
  top_->Restyle();
  notes_side_->SetBackgroundColour(colours.sidebar);
  lists_side_->SetBackgroundColour(colours.sidebar);
  for (auto* button : tools_) button->Restyle();
  foot_->Restyle();
  find_bar_->Restyle();
  search_->SetFont(UiFont(10.5));
  status_->Restyle();
  ShowConnection();
  tree_->Restyle();
  lists_title_->Restyle();
  lists_title_->SetLeft(Tr("Tasks"), colours.bright);
  lists_->Restyle();
  board_panel_->Restyle();
  RestyleTrash();
  backlinks_->SetBackgroundColour(colours.sidebar);
  backlinks_title_->Restyle();
  backlinks_title_->SetLeft(Tr("Backlinks"), colours.bright);
  backlink_list_->Restyle();
  documents_->Restyle();
#ifndef __WXGTK__
  // Also the dialog that chose the theme.
  for (auto* window : wxTopLevelWindows) Dress(window);
#endif
  sidebar_->Layout();
  LayoutContent();
  Refresh();
}

// The sheet keeps its size when something in it is shown or hidden.
void MainFrame::LayoutContent() {
  margin_->Show(!splitter_->IsSplit());
  content_->Layout();
  sheet_->Layout();
}

wxString MainFrame::Hint(CommandId id) {
  const Command& command = CommandOf(id);
  const wxString keys(command.Shortcut());
  return Title(command) + (keys.empty() ? keys : " (" + keys + ")");
}

void MainFrame::ChangeSettings() {
  ApplyAppearance();
  UpdateState();
  RefreshBacklinks();
  SaveSettings(root_, settings_);
  sync_->SetEnabled(settings_.auto_sync);
  CheckReminders();
}

void MainFrame::AskSystem() {
#ifdef __WXGTK__
  // It tells of changes, but may have been too late for the first window.
  if (asked_again_) return;
  asked_again_ = true;
#endif
  FollowSystem();
}

void MainFrame::FollowSystem() {
  const bool light = settings_.light_theme;
  ResolveTheme(settings_, settings_.theme == "system" && SystemIsLight());
  if (settings_.light_theme == light) return;
  ApplyAppearance();
  UpdateState();
}

void MainFrame::SetZoom(int zoom) {
  settings_.zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
  ChangeSettings();
  Report(Tr("Zoom {0}", Percentage(settings_.zoom)));
}

bool MainFrame::HandInTree() const {
  return tree_->IsShownOnScreen() &&
         (tree_->HasFocus() ||
          tree_->GetScreenRect().Contains(wxGetMousePosition()));
}

ListedNotes MainFrame::ListNotes(const std::string& query) {
  const auto& chosen = NoteOrderOf(settings_.sort);
  auto now = workspace_.Listed(query, chosen.order);
  const std::set<std::string> notes(now.ids.begin(), now.ids.end());
  // Those by date change place by themselves. A click has to find the note that
  // was there.
  listed_.dated = !now.dates.empty();
  listed_.saved.clear();
  listed_.waits =
      !now.dates.empty() && now.ids != listed_.ids && HandInTree() &&
      notes == std::set<std::string>(listed_.ids.begin(), listed_.ids.end());
  if (listed_.waits) {
    now.ids = listed_.ids;
  } else {
    listed_.ids = now.ids;
  }
  return now;
}

std::string MainFrame::Searched() const {
  return search_->GetValue().Strip(wxString::both).utf8_string();
}

std::vector<ListItem> MainFrame::TreeItems(const ListedNotes& listed) {
  const auto now = Now();
  KeepFoldedFolders(root_, collapsed_);
  std::vector<ListItem> items;
  for (const auto& row : BuildTree(listed.ids, collapsed_, listed.dates)) {
    ListItem item;
    item.kind = row.folder ? ListItem::Kind::kFolder : ListItem::Kind::kNote;
    item.key = Utf(row.path);
    item.label = Utf(row.name);
    item.depth = row.depth;
    item.expanded = !collapsed_.count(row.path);
    item.icon = Icon::kFile;
    if (row.versions > 0) {
      item.detail = Utf(VersionsLabel(row.versions));
      item.warns = true;
    } else if (row.changed) {
      item.detail = Utf(AgeLabel(*row.changed, now));
      item.yields = true;
    }
    items.push_back(std::move(item));
  }
  return items;
}

std::vector<ListItem> MainFrame::FoundItems(
    const std::string& query, const std::vector<std::string>& ids) {
  std::vector<ListItem> items;
  ListItem count;
  count.kind = ListItem::Kind::kHeading;
  count.label = ids.empty() ? Tr("No matching notes")
                            : Trn(ids.size(), "{0} note", "{0} notes");
  items.push_back(std::move(count));
  for (const auto& row : SearchRows(workspace_, query, ids)) {
    ListItem item;
    item.key = Utf(row.id);
    item.label = Utf(row.text.text);
    item.marks = Characters(row.text);
    item.at = row.at;
    if (row.line > 0) {
      item.depth = 1;
    } else {
      item.icon = Icon::kFile;
      item.detail = Utf(row.folder);
      if (const auto at = versions_.find(row.id); at != versions_.end()) {
        item.detail = Utf(VersionsLabel(at->second));
        item.warns = true;
      }
    }
    items.push_back(std::move(item));
  }
  return items;
}

std::vector<std::string> MainFrame::ShowNotes(const std::string& query) {
  const auto listed = ListNotes(query);
  auto items =
      query.empty() ? TreeItems(listed) : FoundItems(query, listed.ids);
  const wxString open = Current() ? Utf(Current()->Id()) : wxString();
  if (std::exchange(listed_.query, query).empty() == query.empty()) {
    tree_->Replace(std::move(items), open);
  } else {
    tree_->SetItems(std::move(items), open);
  }
  return listed.ids;
}

void MainFrame::SearchTyped() {
  const auto query = Searched();
  if (query == listed_.query) return;
  if (listed_.query.empty()) listed_.top = tree_->Top();
  // Nobody has pointed at these yet.
  listed_.ids.clear();
  if (query.empty()) {
    RefreshSidebar();
    return tree_->ScrollTo(listed_.top);
  }
  ShowNotes(query);
  tree_->ScrollTo(0);
}

void MainFrame::SearchFor(const wxString& query) {
  LeaveBoard();
  SearchCommand();
  search_->SetValue(query);
  search_->SetInsertionPointEnd();
}

void MainFrame::OpenRow(const ListItem& item, bool preview) {
  const std::string id = item.key.utf8_string();
  auto at = item.at;
  if (const auto query = Searched(); !at && !query.empty()) {
    Guard([&] {
      at = PlaceFound(workspace_, query, id);
    });
  }
  auto* document = OpenNote(id, preview);
  if (document != nullptr && at) documents_->GoTo(*document, *at);
}

void MainFrame::RefreshSidebar() {
  const auto query = Searched();
  sort_button_->SetHint(
      Hint(CommandId::kSortNotes) + "\n" +
      Tr("Sorted: {0}", Tr(NoteOrderOf(settings_.sort).title)));
  // What was found tells them too.
  if (!query.empty()) versions_ = CountVersions(workspace_.Tree());
  const auto ids = ShowNotes(query);
  if (query.empty()) versions_ = CountVersions(ids);
  ShowVersions();
  documents_->MarkMissing();
  RefreshBacklinks();
  RefreshBoard();
}

void MainFrame::ShowVersions() {
  for (auto* document : documents_->All()) {
    const auto at = versions_.find(document->Id());
    document->SetVersions(at == versions_.end() ? 0 : at->second);
  }
}

void MainFrame::ShowCurrent() {
  ShowVersions();
  auto* document = Current();
  documents_->Show(document != nullptr);
  empty_->Show(document == nullptr && !board_open_ && !trash_open_);
  board_panel_->Show(board_open_);
  trash_panel_->Show(trash_open_);
  ShowTrashIcon();
  ArrangeSidebar();
  if (document == nullptr) find_bar_->Hide();
  MarkFound();
  LayoutContent();
  message_.clear();
  visits_.Show(document != nullptr ? document->Id() : std::string());
  if (document != nullptr) {
    // A list of tasks is in no folder.
    if (!tree_->Select(Utf(document->Id()))) tree_->Deselect();
    if (document->Session().ReadOnly()) {
      message_ = Tr("Read-only: this file is not UTF-8 text");
      warning_ = true;
    }
  } else {
    // With no note open, none is marked as open.
    tree_->Deselect();
  }
  Recount();
  Report(message_, warning_ && !message_.empty());
  Guard([this] {
    RefreshBacklinks();
  });
}

void MainFrame::Recount() {
  recount_.Stop();
  words_ = Current() ? CountWords(Current()->Text().Bytes()) : 0;
  if (auto* document = Current()) {
    document->Render();
  }
  Guard([this] {
    documents_->MarkMissing();
  });
  UpdateState();
}

void MainFrame::UpdateState() {
  auto* document = Current();
  Report(message_, warning_);
  top_->SetOn(0, IsOn(CommandId::kToggleSidebar));
  top_->SetOn(1, IsOn(CommandId::kBacklinks));
  top_->ShowButtons(!HomeOpen());
  top_->SetPlace(trash_open_    ? kNoPlace
                 : !board_open_ ? kNotesPlace
                 : HomeOpen()   ? kHomePlace
                                : kTasksPlace);
  if (document == nullptr) {
    status_->SetRight("", Colours().muted);
    status_->SetState("", Colours().muted, {});
    SetTitle(trash_open_
                 ? Tr("Trash") + wxString::FromUTF8(" \xe2\x80\x94 Mandu'a")
             : board_open_ ? Utf(board_.Title()) +
                                 wxString::FromUTF8(" \xe2\x80\x94 Mandu'a")
                           : wxString("Mandu'a"));
    return;
  }
  Editor& editor = document->Text();
  if (!editor.VimPrompt().empty()) {
    status_->SetLeft(editor.VimPrompt() + wxString::FromUTF8("\xe2\x96\x8f"),
                     Colours().bright);
  } else if (!editor.VimMessage().empty()) {
    status_->SetLeft(editor.VimMessage(), Colours().text);
  }
  const int position = editor.GetCurrentPos();
  const wxString gap = "    ";
  wxString mode = editor.ModeName();
  if (!mode.empty()) mode += gap;
  wxString place = Tr("Ln {0}, Col {1}", editor.LineFromPosition(position) + 1,
                      editor.GetColumn(position) + 1);
  if (document->Showing() == View::kReading) {
    mode.clear();
    place = Tr("Reading");
  }
  const wxString states[] = {Tr("Saved"), Tr("Saving…"), Tr("Not saved")};
  const bool failed = !document->trouble.empty();
  status_->SetState(document->Session().ReadOnly() ? wxString()
                    : failed                       ? states[2]
                    : editor.GetModify()           ? states[1]
                                                   : states[0],
                    failed ? Colours().warning : Colours().muted,
                    {std::begin(states), std::end(states)});
  if (document->Session().ReadOnly()) mode += Tr("Read-only") + gap;
  if (settings_.zoom != 0) mode += Percentage(settings_.zoom) + gap;
  status_->SetRight(mode + Trn(words_, "{0} word", "{0} words") + gap + place,
                    Colours().muted, mode + place);
  SetTitle(Utf(document->Id()) + wxString::FromUTF8(" \xe2\x80\x94 Mandu'a"));
}

void MainFrame::Report(const wxString& message, bool warning) {
  message_ = message;
  warning_ = warning;
  const bool offers =
      notice_.empty() && !message.empty() && message == offered_;
  if (!offers) offered_.clear();
  const bool restores = trouble_.empty() && !notice_.empty() && !taken_.empty();
  status_->SetLink(restores ? Tr("Restore")
                   : offers ? offer_word_
                            : wxString());
  // What is not saved is told until it is. A conflict notice stays until
  // dismissed, whatever else happens.
  if (!trouble_.empty()) {
    status_->SetLeft(trouble_, Colours().warning, /*whole=*/true);
  } else if (!notice_.empty()) {
    status_->SetLeft(notice_, Colours().warning, /*whole=*/true);
  } else if (!message.empty()) {
    status_->SetLeft(message, warning ? Colours().warning : Colours().muted,
                     /*whole=*/true);
  } else if (trash_open_) {
    status_->SetLeft(Tr("U restore    Space mark    Delete erase    Esc notes"),
                     Colours().muted);
  } else if (board_open_) {
    status_->SetLeft(
        HomeOpen() ? wxString()
                   : Tr("Space tick    Enter open    Ctrl+E date    M move to "
                        "a list"),
        Colours().muted);
  } else {
    // Where the note is, as its tab only has its name.
    wxString folder;
    if (auto* document = Current(); document != nullptr) {
      const wxString id = Utf(document->Id());
      if (id.Contains("/")) folder = id.BeforeLast('/');
      folder.Replace("/", " / ");
    }
    status_->SetLeft(folder, Colours().muted);
  }
}

void MainFrame::Offer(const wxString& message, const wxString& word,
                      std::function<void()> action) {
  // The notice stays, with what it offers.
  if (!notice_.empty()) return Report(message);
  offered_ = message;
  offer_word_ = word;
  status_->OnLinkClick([this, action = std::move(action)] {
    offered_.clear();
    Guard(action);
  });
  Report(message);
}

void MainFrame::OfferUndo(const std::string& path, const std::string& deletion,
                          bool open) {
  Offer(Tr("Moved to the trash: {0}", Utf(path)), Tr("Undo"),
        [this, deletion, open] {
          const auto restored = workspace_.RestoreTrashed(deletion);
          if (open && restored && !restored->folder) {
            documents_->Open(restored->path, /*preview=*/false);
          }
          RefreshSidebar();
          Report(restored ? Tr("Restored {0}", Utf(restored->path))
                          : Tr("It is no longer in the trash"));
        });
}

// Which sidebar there is, if any, for what is shown.
void MainFrame::ArrangeSidebar() {
  const bool tasks = board_open_ && !HomeOpen();
  if (lists_side_->IsShown() != tasks ||
      trash_side_->IsShown() != trash_open_) {
    notes_side_->Show(!tasks && !trash_open_);
    lists_side_->Show(tasks);
    trash_side_->Show(trash_open_);
    sidebar_->Layout();
  }
  const bool show = trash_open_ || (settings_.sidebar_visible && !HomeOpen());
  if (show == splitter_->IsSplit()) return;
  if (show) {
    sidebar_->Show();
    splitter_->SplitVertically(sidebar_, content_,
                               Px(this, settings_.sidebar_width));
  } else {
    settings_.sidebar_width = Dip(this, splitter_->GetSashPosition());
    splitter_->Unsplit(sidebar_);
  }
  LayoutContent();
  ShowConnection();
}

Document* MainFrame::OpenNote(const std::string& id, bool preview) {
  Document* document = nullptr;
  wxWindow* focus = FindFocus();
  Guard([&] {
    document = documents_->Open(id, preview);
    // It may be the one that was already shown below.
    if (document != nullptr) LeaveBoard();
    // Rescanning the notes here would make arrowing through them lag.
    if (document == nullptr) RefreshSidebar();
  });
  // Previewing from the sidebar leaves the keyboard there.
  if (preview && focus == tree_) tree_->SetFocus();
  return document;
}

void MainFrame::Return(bool forward) {
  // The note that was left is right below the tasks or the trash.
  const bool covered = board_open_ || trash_open_;
  if (covered && !forward && documents_->Current() != nullptr) {
    return LeaveBoard();
  }
  auto* document = documents_->Return(forward);
  if (document == nullptr) {
    return Report(forward ? Tr("Nothing to go forward to")
                          : Tr("Nothing to go back to"));
  }
  LeaveBoard();
  document->Focus();
}

// The sidebar folder a dragged row would move to, if that changes anything.
std::optional<std::string> MainFrame::DropFolder(const ListItem& item,
                                                 const wxPoint& point) const {
  // There are no folders in what was found.
  if (!Searched().empty()) return std::nullopt;
  const auto folder = tree_->FolderAt(point);
  if (!folder) return std::nullopt;
  const auto chosen = tree_->Chosen();
  if (item.kind == ListItem::Kind::kNote &&
      std::find(chosen.begin(), chosen.end(), item.key) != chosen.end()) {
    const bool changes =
        std::any_of(chosen.begin(), chosen.end(), [&](const wxString& key) {
          return *folder !=
                 (key.Contains("/") ? key.BeforeLast('/') : wxString());
        });
    if (!changes) return std::nullopt;
    return folder->utf8_string();
  }
  const wxString parent =
      item.key.Contains("/") ? item.key.BeforeLast('/') : wxString();
  if (*folder == parent) return std::nullopt;
  if (item.kind == ListItem::Kind::kFolder &&
      (*folder + "/").StartsWith(item.key + "/")) {
    return std::nullopt;
  }
  return folder->utf8_string();
}

void MainFrame::DragRow(const ListItem& item, const wxPoint& point) {
  const auto folder = DropFolder(item, point);
  if (folder || item.kind == ListItem::Kind::kFolder) {
    const bool going = documents_->DragElsewhere();
    tree_->Mark(folder && going ? std::optional(Utf(*folder)) : std::nullopt);
    return;
  }
  tree_->Mark(std::nullopt);
  documents_->DragNote(item.key.utf8_string(), point);
}

void MainFrame::DropRow(const ListItem& item, const wxPoint& point) {
  tree_->Mark(std::nullopt);
  const std::string key = item.key.utf8_string();
  const auto folder = DropFolder(item, point);
  if (folder || item.kind == ListItem::Kind::kFolder) {
    const bool going = documents_->DragElsewhere();
    documents_->EndDrag();
    if (!folder || !going) return;
    const std::string name = (folder->empty() ? "" : *folder + "/") +
                             key.substr(key.find_last_of('/') + 1);
    if (item.kind == ListItem::Kind::kFolder) {
      MoveFolder(key, name);
    } else {
      const auto chosen = ChosenNotes();
      const bool together =
          std::find(chosen.begin(), chosen.end(), key) != chosen.end();
      MoveNotes(together ? chosen : std::vector{key}, *folder);
    }
    return;
  }
  if (Current() == nullptr) {
    const bool going = documents_->DragElsewhere();
    documents_->EndDrag();
    if (going && empty_->GetScreenRect().Contains(point)) OpenNote(key);
    return;
  }
  Guard([&] {
    documents_->DropNote(key, point);
  });
}

void MainFrame::CreateNote(const std::string& name) {
  Guard([&] {
    const auto id = workspace_.Create(name);
    search_->ChangeValue("");
    RevealPath(collapsed_, id);
    auto* document = documents_->Open(id, /*preview=*/false);
    LeaveBoard();
    RefreshSidebar();
    if (document == nullptr) return;
    document->Text().DocumentEnd();
    Report(Tr("Created {0}", Utf(id)));
  });
}

void MainFrame::NewNote(const std::string& folder) {
  Palette palette(
      this, Tr("Name the new note, e.g. projects/Roadmap"),
      [&folder](const wxString& query) {
        std::vector<ListItem> items;
        if (!query.Strip(wxString::both).empty() && query != Utf(folder)) {
          items.push_back({ListItem::Kind::kCreate, query,
                           Tr("Create \"{0}\"", query), "", 0, true});
        }
        return items;
      },
      Utf(folder));
  palette.Shrink(1);
  palette.ContinueTyping();
  if (const auto choice = palette.Choose()) {
    CreateNote(choice->key.utf8_string());
  }
}

void MainFrame::NewFolder(const std::string& folder) {
  Palette palette(
      this, Tr("Name the new folder, e.g. projects/2027"),
      [&folder](const wxString& query) {
        std::vector<ListItem> items;
        if (!query.Strip(wxString::both).empty() && query != Utf(folder)) {
          items.push_back({ListItem::Kind::kCreate, query,
                           Tr("Create folder \"{0}\"", query), "", 0, true});
        }
        return items;
      },
      Utf(folder));
  palette.Shrink(1);
  palette.ContinueTyping();
  const auto choice = palette.Choose();
  if (!choice) return;
  Guard([&] {
    const auto path = workspace_.CreateFolder(choice->key.utf8_string());
    search_->ChangeValue("");
    RevealPath(collapsed_, path);
    RefreshSidebar();
    tree_->Select(Utf(path), ListItem::Kind::kFolder);
    Report(Tr("Created folder {0}", Utf(path)));
  });
}

void MainFrame::RemoveFolder(const std::string& path) {
  Guard([&] {
    workspace_.RemoveFolder(path);
    collapsed_.erase(path);
    RefreshSidebar();
    Report(Tr("Removed folder {0}", Utf(path)));
  });
}

void MainFrame::Reveal(const std::string& path, gui::Reveal how) {
  const wxWeakRef<MainFrame> self(this);
  ShowInFileManager(HostPath(root_, PathFromUtf8(path)), how,
                    [self](const wxString& reason) {
                      if (self) self->Report(reason, /*warning=*/true);
                    });
}

std::optional<std::string> MainFrame::AskName(wxWindow* parent,
                                              const std::string& current) {
  Palette palette(
      parent, Tr("New name"),
      [&current](const wxString& query) {
        std::vector<ListItem> items;
        if (!query.Strip(wxString::both).empty() && query != Utf(current)) {
          items.push_back({ListItem::Kind::kCreate, query,
                           Tr("Rename to \"{0}\"", query), "", 0, true});
        }
        return items;
      },
      Utf(current));
  palette.Shrink(1);
  // Only the name: the folder is seldom what changes.
  const wxString shown = Utf(current);
  palette.SelectFrom(shown.Find('/', /*fromEnd=*/true) + 1);
  const auto choice = palette.Choose();
  if (!choice) return std::nullopt;
  return choice->key.utf8_string();
}

std::vector<std::string> MainFrame::ChosenNotes() const {
  std::vector<std::string> ids;
  if (!notes_side_->IsShownOnScreen()) return ids;
  for (const auto& key : tree_->Chosen()) ids.push_back(key.utf8_string());
  return ids;
}

void MainFrame::MoveToFolder(const std::vector<std::string>& ids) {
  std::vector<std::string> tree;
  Guard([&] {
    tree = workspace_.Tree();
  });
  Palette palette(
      this, Tr("Move to a folder, or name a new one"),
      [&](const wxString& query) {
        std::vector<ListItem> items;
        for (const auto& choice : FoldersFor(tree, ids, query.utf8_string())) {
          ListItem item;
          // Nothing without a key can be chosen.
          item.key = "/" + Utf(choice.path);
          item.label = Utf(choice.label);
          item.icon = Icon::kFolder;
          if (choice.created) {
            item.kind = ListItem::Kind::kCreate;
            item.icon = Icon::kFolderPlus;
          }
          items.push_back(std::move(item));
        }
        return items;
      });
  const auto choice = palette.Choose();
  if (choice) MoveNotes(ids, choice->key.Mid(1).utf8_string());
}

void MainFrame::MoveNotes(const std::vector<std::string>& ids,
                          const std::string& folder) {
  Guard([&] {
    // Links are rewritten on disk, so every edit has to be there first.
    if (!documents_->SaveAll()) return;
    const FolderMove move = workspace_.MoveNotes(ids, folder);
    if (move.notes.empty()) return;
    ShowMove(move);
    Offer(Utf(AboutMove(move.notes.size(), move.path)) +
              Relinked(move.relinked.size()),
          Tr("Undo"), [this, move] {
            if (!documents_->SaveAll()) return;
            const FolderMove back = workspace_.MoveBack(move);
            ShowMove(back);
            Report(Trn(back.notes.size(), "{0} note is back in its place",
                       "{0} notes are back in their places"));
          });
  });
}

// The open notes and the list follow what moved.
void MainFrame::ShowMove(const FolderMove& move) {
  documents_->Follow(move);
  documents_->Reload();
  for (const auto& [from, to] : move.notes) RevealPath(collapsed_, to);
  RefreshSidebar();
  if (!move.notes.empty()) tree_->Select(Utf(move.notes.front().second));
  UpdateState();
}

void MainFrame::TrashNotes(const std::vector<std::string>& ids) {
  Guard([&] {
    if (!documents_->SaveAll()) return;
    const auto deletions = workspace_.TrashNotes(ids);
    for (const auto& id : ids) {
      if (auto* document = documents_->FindNote(id)) {
        documents_->Discard(*document);
      }
    }
    RefreshSidebar();
    Offer(Trn(deletions.size(), "{0} note moved to the trash",
              "{0} notes moved to the trash"),
          Tr("Undo"), [this, deletions] {
            std::size_t back = 0;
            for (const auto& deletion : deletions) {
              if (workspace_.RestoreTrashed(deletion)) ++back;
            }
            RefreshSidebar();
            Report(Trn(back, "{0} note is back", "{0} notes are back"));
          });
  });
}

// What Delete does in the list, which keeps the keyboard with the next row.
void MainFrame::RemoveRow(const ListItem& item) {
  const std::string key = item.key.utf8_string();
  if (item.kind == ListItem::Kind::kFolder) return DeleteFolder(key);
  auto ids = ChosenNotes();
  if (ids.empty()) ids.push_back(key);
  std::vector<wxString> gone;
  for (const auto& id : ids) gone.push_back(Utf(id));
  const auto next = tree_->Neighbour(gone);
  ids.size() > 1 ? TrashNotes(ids) : TrashNote(key);
  tree_->SetFocus();
  if (next) tree_->Select(next->key, next->kind);
}

void MainFrame::RenameNote(const std::string& id) {
  if (const auto name = AskName(this, id)) MoveNote(id, *name);
}

void MainFrame::RenameFolder(const std::string& path) {
  if (const auto name = AskName(this, path)) MoveFolder(path, *name);
}

void MainFrame::MoveFolder(const std::string& path, const std::string& name) {
  Guard([&] {
    // Links are rewritten on disk, so every edit has to be there first.
    if (!documents_->SaveAll()) return;
    const FolderMove move = workspace_.RenameFolder(path, name);
    if (move.path == path) return;
    documents_->Follow(move);
    documents_->Reload();
    // Folders inside stay as open or closed as they were.
    MoveCollapsed(collapsed_, path, move.path);
    RevealPath(collapsed_, move.path);
    RefreshSidebar();
    tree_->Select(Utf(move.path), ListItem::Kind::kFolder);
    UpdateState();
    Report(Tr("Moved to {0}", Utf(move.path)) + Relinked(move.relinked.size()));
  });
}

void MainFrame::DeleteFolder(const std::string& path) {
  std::error_code error;
  if (std::filesystem::is_empty(root_ / PathFromUtf8(path), error) && !error) {
    return RemoveFolder(path);
  }
  Guard([&] {
    const auto ids = workspace_.Notes();
    const auto notes =
        std::count_if(ids.begin(), ids.end(), [&](const auto& id) {
          return id.starts_with(path + "/");
        });
    Question question(
        this, "Mandu'a",
        {Tr("Move the folder \"{0}\" to the trash?", Utf(path)),
         Tr("It holds {0}. You can restore it from the trash.",
            Trn(static_cast<std::size_t>(notes), "{0} note", "{0} notes")),
         Tr("&Move to Trash"), Tr("&Cancel")});
    if (!question.Ask()) return;
    if (!documents_->SaveAll()) return;
    const auto deletion = workspace_.TrashFolder(path);
    documents_->DiscardFolder(path);
    RefreshSidebar();
    OfferUndo(path, deletion, /*open=*/false);
  });
}

std::optional<std::string> MainFrame::MoveNote(const std::string& id,
                                               const std::string& name) {
  std::optional<std::string> moved;
  Guard([&] {
    // Links are rewritten on disk, so every edit has to be there first.
    if (!documents_->SaveAll()) return;
    std::string renamed;
    std::vector<std::string> relinked;
    if (auto* document = documents_->FindNote(id)) {
      const std::string before = document->Session().Contents();
      renamed = document->Session().Rename(name, &relinked);
      // Moving a note can rewrite its links and its title.
      const std::string& after = document->Session().Contents();
      if (after != before) {
        const auto at =
            static_cast<std::size_t>(document->Text().GetCurrentPos());
        document->Load();
        document->Text().GotoPos(
            static_cast<int>(KeepPlace(before, after, at)));
      }
      documents_->Retitle(*document);
    } else {
      renamed = workspace_.Rename(id, name, &relinked);
    }
    documents_->Follow({renamed, {{id, renamed}}, {}});
    documents_->Reload();
    RefreshSidebar();
    UpdateState();
    Report(Tr("Renamed to {0}", Utf(renamed)) + Relinked(relinked.size()));
    moved = renamed;
  });
  return moved;
}

void MainFrame::DuplicateNote(const std::string& id) {
  Guard([&] {
    if (auto* document = documents_->FindNote(id)) {
      if (!documents_->Save(*document)) return;
    }
    documents_->Open(workspace_.Duplicate(id), /*preview=*/false);
    RefreshSidebar();
  });
}

// By value, as the name may be that of a tab that is about to close.
void MainFrame::TrashNote(std::string id) {
  Guard([&] {
    auto* document = documents_->FindNote(id);
    if (document != nullptr && !documents_->Save(*document)) return;
    const auto deletion = workspace_.Trash(id);
    if (!deletion) return;
    if (document != nullptr) documents_->Discard(*document);
    RefreshSidebar();
    OfferUndo(id, *deletion, /*open=*/document != nullptr);
  });
}

void MainFrame::Activate(const ListItem& item) {
  const std::string key = item.key.utf8_string();
  if (item.kind == ListItem::Kind::kFolder) {
    if (!collapsed_.erase(key)) collapsed_.insert(key);
    const wxString path = item.key;
    Guard([&] {
      RefreshSidebar();
      // Keys such as Delete act on what was clicked, not on the open note.
      tree_->Select(path, ListItem::Kind::kFolder);
    });
  } else {
    OpenRow(item, /*preview=*/false);
  }
}

void MainFrame::Popup(const std::vector<Choice>& choices, int marked) {
  wxMenu menu;
  int id = 0;
  for (const auto& [label, action] : choices) {
    ++id;
    if (label.empty()) {
      menu.AppendSeparator();
    } else {
      menu.Append(id, label, "", marked < 0 ? wxITEM_NORMAL : wxITEM_RADIO);
      if (id == marked + 1) menu.Check(id, true);
    }
  }
  const wxPoint place = std::exchange(menu_place_, wxDefaultPosition);
  const int chosen = [&] {
    const MenuOpen open;
    return GetPopupMenuSelectionFromUser(
        menu, place == wxDefaultPosition ? place : ScreenToClient(place));
  }();
  if (chosen > 0 && chosen <= id) {
    Guard(choices[static_cast<std::size_t>(chosen - 1)].second);
  }
}

void MainFrame::SidebarMenu(const ListItem* item) {
  if (item == nullptr) {
    return Popup({{Tr("New Note"),
                   [this] {
                     NewNote();
                   }},
                  {Tr("New Folder"),
                   [this] {
                     NewFolder();
                   }},
                  {"", nullptr},
                  {Title(CommandOf(CommandId::kSortNotes)),
                   [this] {
                     CallAfter([this] {
                       SortNotesCommand();
                     });
                   }},
                  {Tr("Open Notes Folder"), [this] {
                     Reveal("", gui::Reveal::kFolder);
                   }}});
  }
  const std::string key = item->key.utf8_string();
  if (item->kind == ListItem::Kind::kFolder) {
    const ListItem folder = *item;
    std::vector<Choice> choices = {
        {Tr("New Note Here"),
         [this, key] {
           NewNote(key + "/");
         }},
        {Tr("New Folder Here"),
         [this, key] {
           NewFolder(key + "/");
         }},
        {"", nullptr},
        {item->expanded ? Tr("Collapse") : Tr("Expand"),
         [this, folder] {
           Activate(folder);
         }},
        {Title(CommandOf(CommandId::kCollapseAll)),
         [this] {
           CollapseAllCommand();
         }},
        {Tr("Open Folder"), [this, key] {
           Reveal(key, gui::Reveal::kFolder);
         }}};
    std::error_code gone;
    const bool empty =
        std::filesystem::is_empty(root_ / PathFromUtf8(key), gone) && !gone;
    choices.insert(
        choices.end(),
        {{"", nullptr},
         {Tr("Rename..."),
          [this, key] {
            RenameFolder(key);
          }},
         {empty ? Tr("Remove Empty Folder") : Tr("Move to Trash"), [this, key] {
            DeleteFolder(key);
          }}});
    return Popup(choices);
  }
  if (const auto ids = ChosenNotes(); !ids.empty()) {
    return Popup({{Title(CommandOf(CommandId::kMoveToFolder)),
                   [this, ids] {
                     CallAfter([this, ids] {
                       MoveToFolder(ids);
                     });
                   }},
                  {"", nullptr},
                  {Tr("Move to Trash"), [this, ids] {
                     TrashNotes(ids);
                   }}});
  }
  Popup({{Tr("Open"),
          [this, key] {
            OpenNote(key);
          }},
         {Tr("Open to the Side"),
          [this, key] {
            if (OpenNote(key)) documents_->SplitCurrent(DropZone::kRight);
          }},
         {"", nullptr},
         {Tr("Rename..."),
          [this, key] {
            RenameNote(key);
          }},
         {Title(CommandOf(CommandId::kMoveToFolder)),
          [this, key] {
            CallAfter([this, key] {
              MoveToFolder({key});
            });
          }},
         {Tr("Duplicate"),
          [this, key] {
            DuplicateNote(key);
          }},
         {Tr("Copy Path"),
          [this, key] {
            CopyPath(key);
          }},
         {Tr("Open Containing Folder"),
          [this, key] {
            ShowNote(key);
          }},
         {"", nullptr},
         {Tr("Move to Trash"), [this, key] {
            TrashNote(key);
          }}});
}

void MainFrame::TabMenu(Document&) {
  Popup({{Tr("Close"),
          [this] {
            CloseTabCommand();
          }},
         {Tr("Close Others"),
          [this] {
            CloseOthersCommand();
          }},
         {Tr("Close to the Right"),
          [this] {
            CloseRightCommand();
          }},
         {Tr("Close All"),
          [this] {
            CloseAllCommand();
          }},
         {"", nullptr},
         {Tr("Split Right"),
          [this] {
            SplitRightCommand();
          }},
         {Tr("Split Down"),
          [this] {
            SplitDownCommand();
          }},
         {"", nullptr},
         {Tr("Copy Path"),
          [this] {
            CopyPathCommand();
          }},
         {Tr("Open Containing Folder"),
          [this] {
            ContainingFolderCommand();
          }},
         {Tr("Reveal in Sidebar"), [this] {
            RevealCommand();
          }}});
}

void MainFrame::EditorMenu(Document& document) {
  documents_->ShowTab(document);
  // By the time that it is chosen the pointer is elsewhere.
  const auto table = document.Text().TableUnder();
  std::vector<std::pair<wxString, std::function<void()>>> items = {
      {Tr("Undo"),
       [this] {
         UndoCommand();
       }},
      {Tr("Redo"),
       [this] {
         RedoCommand();
       }},
      {"", nullptr},
      {Tr("Cut"),
       [this] {
         CutCommand();
       }},
      {Tr("Copy"),
       [this] {
         CopyCommand();
       }},
      {Tr("Paste"),
       [this] {
         PasteCommand();
       }},
      {Tr("Insert File..."),
       [this] {
         InsertFileCommand();
       }},
      {Tr("Select All"),
       [this] {
         SelectAllCommand();
       }},
      {"", nullptr},
      {Tr("Rename Note..."),
       [this] {
         RenameCommand();
       }},
      {Tr("Copy Note Path"),
       [this] {
         CopyPathCommand();
       }},
      {Tr("Open Containing Folder"), [this] {
         ContainingFolderCommand();
       }}};
  if (table) {
    items.insert(items.begin(), {{Tr("Table..."),
                                  [this, &document, at = *table] {
                                    EditTable(document, at);
                                  }},
                                 {Tr("Edit Source"),
                                  [&document, at = *table] {
                                    document.Text().EnterTable(at);
                                  }},
                                 {"", nullptr}});
  }
  Popup(items);
}

void MainFrame::ReaderMenu(Document& document) {
  documents_->ShowTab(document);
  // Choosing an item must not depend on where the focus went meanwhile.
  document.Reader()->SetFocus();
  Popup({{Tr("Copy"),
          [this] {
            CopyCommand();
          }},
         {Tr("Select All"),
          [this] {
            SelectAllCommand();
          }},
         {"", nullptr},
         {Tr("Edit Source"),
          [this] {
            if (auto* current = Current()) ShowAs(*current, View::kSource);
          }},
         {Tr("Copy Note Path"),
          [this] {
            CopyPathCommand();
          }},
         {Tr("Open Containing Folder"), [this] {
            ContainingFolderCommand();
          }}});
}

void MainFrame::OfferUnmake(const std::string& id, const std::string& origin) {
  Offer(Tr("Created {0}", Utf(id)), Tr("Undo"), [this, id, origin] {
    if (!documents_->SaveAll()) return;
    if (!workspace_.TakeBackLinked(id)) {
      return Report(Tr("{0} has changed since, and stays", Utf(id)));
    }
    OpenNote(origin);
    if (auto* made = documents_->FindNote(id)) documents_->Discard(*made);
    RefreshSidebar();
    Report(Tr("Moved to the trash: {0}", Utf(id)));
  });
}

void MainFrame::Follow(Document& from, const std::string& target) {
  if (markdown::IsWebAddress(target)) {
    if (!wxLaunchDefaultBrowser(Utf(target))) {
      CopyText(Utf(target), Tr("No browser opened. The link was copied"));
    }
    return;
  }
  const View view = from.Showing();
  const auto go = [&](const LinkedNote& to) {
    Document* opened = OpenNote(to.id);
    if (opened == nullptr) return;
    ShowAs(*opened, view);
    if (to.at) documents_->GoTo(*opened, *to.at);
  };
  // A missing note is created, and headings are looked for on disk.
  if (!documents_->SaveAll()) return;
  if (target.starts_with("wiki:")) {
    const std::string origin = from.Id();
    const auto to = workspace_.OpenLink(origin, target.substr(5));
    go(to);
    RefreshSidebar();
    if (to.created) OfferUnmake(to.id, origin);
    return;
  }
  if (const auto to = workspace_.FollowLink(from.Id(), target)) return go(*to);
  auto path = markdown::LinkedPath(from.Id(), target);
  if (!path) {
    return CopyText(wxString::FromUTF8(target.data(), target.size()),
                    Tr("Link copied"));
  }
  if (path->ends_with(".md")) path->resize(path->size() - 3);
  if (LinkedFile(root_, from.Id(), target)) {
    return CopyText(wxString::FromUTF8(path->data(), path->size()),
                    Tr("File path copied"));
  }
  Report(
      Tr("No such note: {0}", wxString::FromUTF8(path->data(), path->size())),
      /*warning=*/true);
}

void MainFrame::Find(bool forward) {
  auto* document = Current();
  if (document == nullptr) return;
  const wxString wanted = find_bar_->Wanted();
  MarkFound();
  find_bar_->Tell(document->Text().Find(wanted, forward)
                      ? document->Text().Matches(wanted)
                      : Editor::Place());
}

void MainFrame::OpenFind(bool replacing) {
  auto* document = Current();
  if (document == nullptr) return;
  // Matches are found and marked in the source.
  if (document->Showing() == View::kReading) {
    ShowAs(*document, View::kSource);
    read_ = document->Id();
  }
  wxString selected = document->Text().GetSelectedText();
  if (selected.Contains("\n")) selected.clear();
  find_bar_->Open(selected, replacing);
  LayoutContent();
  MarkFound();
  find_bar_->Tell(document->Text().Matches(find_bar_->Wanted()));
}

void MainFrame::CloseFind() {
  find_bar_->Hide();
  MarkFound();
  LayoutContent();
  auto* document = Current();
  const std::string read = std::exchange(read_, {});
  if (document == nullptr) return;
  if (document->Id() == read && document->Showing() == View::kSource) {
    ShowAs(*document, View::kReading);
  }
  document->Focus();
}

// Only in the note in use, while the bar is there.
void MainFrame::MarkFound() {
  const auto* current = find_bar_->IsShown() ? Current() : nullptr;
  for (const auto& id : documents_->Ids()) {
    auto* document = documents_->FindNote(id);
    if (document == nullptr) continue;
    document->Text().MarkMatches(document == current ? find_bar_->Wanted()
                                                     : wxString());
  }
}

void MainFrame::Replace(bool all) {
  auto* document = Current();
  if (document == nullptr) return;
  const wxString wanted = find_bar_->Wanted();
  if (!all) {
    document->Text().ReplaceMatch(wanted, find_bar_->Replacement());
    return Find(/*forward=*/true);
  }
  const int count =
      document->Text().ReplaceMatches(wanted, find_bar_->Replacement());
  find_bar_->Tell(document->Text().Matches(wanted));
  Report(Trn(static_cast<std::size_t>(count),
             "Replaced {0} match. Ctrl+Z in the note undoes it",
             "Replaced {0} matches. Ctrl+Z in the note undoes it"));
}

void MainFrame::ReloadExternalChanges() {
  // A note that is gone closes, and the answer may be for it.
  reload_later_ = MenuOpen::Answering();
  // A disk that is not connected closes nothing.
  if (reload_later_ || IsMissing(root_)) return;
  Guard([this] {
    workspace_.InvalidateIndex();
    const auto before = documents_->Ids();
    documents_->Reload();
    const auto open = documents_->Ids();
    std::copy_if(before.begin(), before.end(), std::back_inserter(closed_),
                 [&](const auto& id) {
                   return std::find(open.begin(), open.end(), id) == open.end();
                 });
    TellTaken();
    const ListItem* selected = tree_->Current();
    const wxString folder =
        selected != nullptr && selected->kind == ListItem::Kind::kFolder
            ? selected->key
            : wxString();
    RefreshSidebar();
    if (!folder.empty()) tree_->Select(folder, ListItem::Kind::kFolder);
  });
}

void MainFrame::KeepMaximized(bool maximized) {
  if (maximized == settings_.maximized) return;
  settings_.maximized = maximized;
  Guard([this] {
    SaveSettings(root_, settings_);
  });
}

void MainFrame::SaveLayout() {
  KeepMaximized(IsMaximized());
  Guard([this] {
    SaveSession(root_, documents_->State());
    if (splitter_->IsSplit()) {
      const int width = Dip(this, splitter_->GetSashPosition());
      if (width != settings_.sidebar_width) {
        settings_.sidebar_width = width;
        SaveSettings(root_, settings_);
      }
    }
  });
}

void MainFrame::CopyOrPaste(bool paste) {
  // The fields, such as the one for searching, are not the editor.
  if (auto* field = wxDynamicCast(FindFocus(), wxTextCtrl)) {
    return paste ? field->Paste() : field->Copy();
  }
  Guard([this, paste] {
    paste ? PasteCommand() : CopyCommand();
  });
}

void MainFrame::HandleShortcut(wxKeyEvent& event) {
  const int key = event.GetKeyCode();
  if (key == WXK_SHIFT || key == WXK_CONTROL || key == WXK_ALT) {
    return event.Skip();
  }
  auto* document = Current();
  if (std::exchange(formatting_, false)) {
    Report("");
    if (document != nullptr && document->Text().HasFocus() &&
        !event.ControlDown() && !event.AltDown()) {
      return RunFormat(key);
    }
  }
  if (key == WXK_ESCAPE && documents_->CancelDrag()) return;
  if (find_bar_->HandleKey(event)) return;
  if (key == WXK_ESCAPE) {
    if (document && document->Text().HasFocus() &&
        (document->Text().Modal() || document->Text().AutoCompActive())) {
      return event.Skip();
    }
    if (trash_search_->HasFocus()) {
      trash_search_->Clear();
      trash_list_->SetFocus();
    } else if (search_->HasFocus()) {
      search_->Clear();
      if (document) document->Focus();
    } else if (!notice_.empty()) {
      notice_.clear();
      taken_.clear();
      Report("");
    } else if (tree_->HasFocus() && !Searched().empty() &&
               tree_->Chosen().empty()) {
      search_->Clear();
    } else {
      event.Skip();
    }
    return;
  }
  if (AsksForCommands(event)) return PaletteCommand();
  // Dispatched here because a focused control may bind the same keys and
  // swallow them before the menu bar sees them.
  for (const Command& command : Commands()) {
    wxAcceleratorEntry accelerator;
    if (command.Shortcut()[0] != '\0' &&
        accelerator.FromString(wxString("\t") + command.Shortcut()) &&
        accelerator.GetKeyCode() == key &&
        accelerator.GetFlags() == event.GetModifiers()) {
      return Run(command);
    }
  }
  if (event.GetModifiers() == (wxMOD_ALT | wxMOD_SHIFT) &&
      (key == WXK_LEFT || key == WXK_RIGHT)) {
    return documents_->MoveTab(key == WXK_RIGHT ? 1 : -1);
  }
  if (event.AltDown() && !event.ControlDown() && key >= '1' && key <= '9' &&
      document != nullptr) {
    const auto pane = documents_->Pane(*document);
    const auto index = static_cast<std::size_t>(key - '1');
    if (index < pane.size()) documents_->ShowTab(*pane[index]);
    return;
  }
  // As in VS Code, the second key of this chord does not need Ctrl.
  if (chord_ && key == 'V' && !event.AltDown()) {
    chord_ = false;
    Guard([this] {
      SidePreviewCommand();
    });
    return;
  }
  if (!event.ControlDown() || event.AltDown()) {
    chord_ = false;
    return event.Skip();
  }
  const bool chord = std::exchange(chord_, false);
  const bool shift = event.ShiftDown();
  if (key == 'K' && !shift) {
    chord_ = true;
  } else if (key == 'T' && !shift) {
    if (document == nullptr || !document->Text().HasFocus() ||
        document->Session().ReadOnly()) {
      return;
    }
    formatting_ = true;
    Report(FormatKeys());
  } else if (key == ']' && !shift) {
    Guard([this] {
      FollowLinkCommand();
    });
  } else if (shift && (key == 'C' || key == 'V')) {
    // As in terminals, for hands that are used to them.
    CopyOrPaste(key == 'V');
  } else if (key == 'W' && shift) {
    CloseTabCommand();
  } else if (key == 'W' && chord) {
    CloseAllCommand();
  } else if (key == WXK_TAB) {
    documents_->Step(shift ? -1 : 1);
  } else if (key == WXK_PAGEDOWN || key == WXK_PAGEUP) {
    const int step = key == WXK_PAGEDOWN ? 1 : -1;
    shift ? documents_->MoveTab(step) : documents_->Step(step);
    // `Ctrl+=` is a menu shortcut; these are its other spellings.
  } else if (key == '+' || key == WXK_NUMPAD_ADD || (key == '=' && shift)) {
    Guard([this] {
      ZoomInCommand();
    });
  } else if (key == WXK_NUMPAD_SUBTRACT) {
    Guard([this] {
      ZoomOutCommand();
    });
  } else {
    event.Skip();
  }
}

void MainFrame::HandleClose(wxCloseEvent& event) {
  if (!CloseTask() && event.CanVeto()) {
    event.Veto();
    return;
  }
  if (!documents_->SaveAll() && event.CanVeto() && !Discards(this)) {
    event.Veto();
    return;
  }
  SaveLayout();
  KeepNotesFolder(root_);
  if (event.CanVeto() && Stays()) {
    event.Veto();
    return StayHidden();
  }
  autosave_.Stop();
  recount_.Stop();
  Hide();
  tray_.reset();
  // Another window may take its place, also while this one finishes.
  notifier_.reset();
#ifndef __WXGTK__
  listener_.reset();
#else
  // Otherwise the window would go away only after the wait below.
  gdk_display_flush(gdk_display_get_default());
#endif
  workspace_.OnChange({});
  server_setup_.reset();
  // Sending the last edits may take a few seconds.
  sync_.reset();
  // Tearing down the tabs must not call back into a half-destroyed window.
  documents_->SetHandlers({});
  wheel_.reset();
  Destroy();
}

}  // namespace mandua::gui
