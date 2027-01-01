// The home and the tasks in the window: what their rows do to the notes.

#include <wx/clipbrd.h>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mandua/dates.h"
#include "mandua/fuzzy.h"
#include "mandua/sync/setup.h"
#include "mandua/tasks.h"
#include "mandua/tasks_view.h"

#include "desktop/bar.h"
#include "desktop/board_panel.h"
#include "desktop/date_dialog.h"
#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/names.h"
#include "desktop/palette.h"

namespace mandua::gui {
namespace {

using Scope = TaskScope::Kind;

// How the sidebar tells its lines apart.
wxString KeyOf(const TaskScope& scope) {
  if (scope.kind == Scope::kNote) return "n:" + Utf(scope.id);
  return scope.kind == Scope::kUpcoming ? "upcoming" : "today";
}

Icon IconOf(const TaskScope& scope) {
  if (scope.kind == Scope::kToday) return Icon::kCalendarCheck;
  if (scope.kind == Scope::kUpcoming) return Icon::kCalendar;
  if (scope.id == kInbox) return Icon::kInbox;
  return IsTaskList(scope.id) ? Icon::kBullets : Icon::kFile;
}

// A list that can be renamed and removed.
bool OwnList(const TaskScope& scope) {
  return scope.kind == Scope::kNote && IsTaskList(scope.id) &&
         scope.id != kInbox;
}

std::string ListId(const std::string& name) {
  return std::string(kInbox) + "/" + name;
}

}  // namespace

wxWindow* MainFrame::BuildBoard(wxWindow* parent) {
  BoardPanel::Handlers handlers;
  handlers.tick = [this](std::size_t row) {
    EditBoard([this, row] {
      return board_.Tick(row, Now());
    });
  };
  handlers.move = [this](std::size_t row) {
    MoveTask(row);
  };
  handlers.open = [this](std::size_t row) {
    ActOnRow(row);
  };
  handlers.menu = [this](std::size_t row) {
    menu_place_ = board_panel_->MenuPlace();
    TaskMenu(row);
  };
  handlers.add = [this](const std::string& text) {
    return AddTask(text, /*to_inbox=*/false);
  };
  handlers.step = [this](int step) {
    StepList(step);
  };
  handlers.letter = [this](char letter) {
    return BoardLetter(letter);
  };
  handlers.new_note = [this] {
    NewNote();
  };
  handlers.undo = [this] {
    UndoTask();
  };
  handlers.remove = [this] {
    DeleteTaskCommand();
  };
  handlers.leave = [this] {
    LeaveBoard();
  };
  handlers.card = CardHandlers();
  handlers.welcome = {[this] {
                        StartHere();
                      },
                      [this] {
                        ConnectPhoneCommand();
                      },
                      [this] {
                        ChooseFolder();
                      },
                      [this] {
                        SetUpSyncCommand();
                      }};
  board_panel_ = new BoardPanel(parent, settings_, std::move(handlers));
  board_panel_->Hide();
  return board_panel_;
}

wxWindow* MainFrame::BuildLists(wxWindow* parent) {
  lists_side_ = new wxPanel(parent);
  lists_title_ =
      new Bar(lists_side_, {&Theme::sidebar, 10.5, wxFONTWEIGHT_BOLD, 30});
  lists_ = new NoteList(lists_side_, &Theme::sidebar);
  NameIt(lists_, Tr("Lists"));
  const auto show = [this](const ListItem& item) {
    // By value, as the lines are about to be replaced.
    const wxString key = item.key;
    for (const auto& entry : board_.Entries()) {
      if (KeyOf(entry.scope) != key) continue;
      ShowTasks(TaskScope(entry.scope), /*focus=*/false);
      return;
    }
  };
  NoteList::Handlers handlers;
  handlers.select = show;
  handlers.activate = [this](const ListItem&) {
    board_panel_->Focus();
  };
  handlers.remove = [this](const ListItem&) {
    TrashList();
  };
  handlers.menu = [this, show](const ListItem* item) {
    menu_place_ = lists_->MenuPlace();
    if (item != nullptr) show(*item);
    ListMenu(item != nullptr);
  };
  lists_->SetHandlers(std::move(handlers));
  auto* button = new IconButton(lists_side_, Icon::kPlus,
                                Hint(CommandId::kNewList), [this] {
                                  Run(CommandOf(CommandId::kNewList));
                                });
  tools_.push_back(button);
  auto* first = new wxBoxSizer(wxHORIZONTAL);
  first->Add(lists_title_, 1, wxALIGN_CENTRE_VERTICAL);
  first->Add(button, 0, wxALIGN_CENTRE_VERTICAL);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  const int gap = FromDIP(8);
  sizer->Add(first, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  sizer->Add(lists_, 1, wxEXPAND);
  lists_side_->SetSizer(sizer);
  lists_side_->Hide();
  return lists_side_;
}

void MainFrame::ShowBoard(const TaskScope& scope, bool focus) {
  if (!CloseTask()) return;
  if (!board_open_) {
    if (auto* document = Current()) document->Text().FinishDate();
    if (!documents_->SaveAll()) return;
    workspace_.InvalidateIndex();
  }
  const bool other =
      !board_open_ || trash_open_ || HomeOpen() != (scope.kind == Scope::kHome);
  board_open_ = true;
  trash_open_ = false;
  Guard([&] {
    board_.Show(scope, Now());
  });
  FillBoard(/*stay=*/false);
  if (other) ShowCurrent();
  UpdateState();
  if (focus) board_panel_->Focus();
}

void MainFrame::HomeCommand() {
  if (HomeOpen()) return board_panel_->Focus();
  ShowBoard({Scope::kHome});
}

void MainFrame::NotesCommand() {
  if (board_open_ || trash_open_) return LeaveBoard();
  if (auto* document = Current()) document->Focus();
}

void MainFrame::TasksCommand() {
  if (board_open_ && !HomeOpen()) return LeaveBoard();
  ShowTasks({});
}

void MainFrame::LeaveBoard() {
  if (trash_open_) return LeaveTrash();
  if (!board_open_ || !CloseTask()) return;
  board_open_ = false;
  // Only how many there are for today matters now.
  Guard([this] {
    board_.Show({}, Now());
  });
  FillBoard(/*stay=*/false);
  ShowCurrent();
  if (auto* document = Current()) document->Focus();
}

void MainFrame::RefreshBoard() {
  if (trash_open_) FillTrash(TrashedKey());
  ShowTrashIcon();
  Guard([this] {
    const Moment now = Now();
    if (now.day != day_) documents_->RefreshDates();
    day_ = now.day;
    board_.Refresh(now);
    FillBoard(/*stay=*/true);
  });
}

void MainFrame::FillBoard(bool stay) {
  top_->SetCount(kTasksPlace, board_.Count());
  if (!board_open_) return;
  BoardPanel::Content content;
  content.home = HomeOpen();
  content.welcome = content.home && sync::OffersSetup(root_);
  content.title = Utf(board_.Title());
  if (board_.Scope().kind == Scope::kToday) content.more = Utf(LongDay(day_));
  content.rows = board_.Rows();
  content.open = FindOpen();
  TaskCard& card = board_panel_->Card();
  if (!open_in_.empty() && !content.open && !card.Busy()) {
    // It is gone, or belongs to another list now.
    const wxString typed = card.Unsaved();
    const bool focused = card.IsDescendant(wxWindow::FindFocus());
    card.Forget();
    open_in_.clear();
    if (focused) board_panel_->Focus();
    if (!typed.empty()) KeepTyped(typed);
  }
  board_panel_->Show(std::move(content), stay);

  std::vector<ListItem> items;
  bool lists = false;
  bool notes = false;
  const auto heading = [&](const wxString& name) {
    ListItem item;
    item.kind = ListItem::Kind::kHeading;
    item.label = name;
    items.push_back(std::move(item));
  };
  for (const auto& entry : board_.Entries()) {
    if (OwnList(entry.scope) && !std::exchange(lists, true)) {
      heading(Tr("Lists"));
    }
    if (entry.scope.kind == Scope::kNote && !IsTaskList(entry.scope.id) &&
        !std::exchange(notes, true)) {
      heading(Tr("In notes"));
    }
    ListItem item;
    item.key = KeyOf(entry.scope);
    item.label = Utf(entry.name);
    item.icon = IconOf(entry.scope);
    if (entry.count > 0) item.detail = wxString::Format("%zu", entry.count);
    items.push_back(std::move(item));
  }
  lists_->SetItems(std::move(items),
                   HomeOpen() ? wxString() : KeyOf(board_.Scope()));
}

bool MainFrame::EditBoard(const std::function<bool()>& edit) {
  // Changes are made to the files, so open notes have to be there.
  if (!documents_->SaveAll()) return false;
  bool done = false;
  Guard([&] {
    done = edit();
    Report(done ? wxString() : Tr("That task is not there any more"),
           /*warning=*/!done);
  });
  adopting_ = true;
  Guard([this] {
    documents_->Adopt();
  });
  adopting_ = false;
  RefreshSidebar();
  return done;
}

void MainFrame::ActOnRow(std::size_t row) {
  const TaskRow chosen = board_.Rows().at(row);
  switch (chosen.kind) {
    case TaskRow::Kind::kFold:
      board_.Fold(Now());
      return FillBoard(/*stay=*/true);
    case TaskRow::Kind::kMore:
      return ShowTasks({});
    case TaskRow::Kind::kFind:
      return QuickOpenCommand();
    case TaskRow::Kind::kTask:
      return ToggleTask(row);
    default:
      if (auto* document = OpenNote(chosen.task.id)) document->Focus();
  }
}

bool MainFrame::AddTask(const std::string& text, bool to_inbox) {
  std::string id;
  const bool added = EditBoard([&] {
    id = to_inbox ? board_.AddToInbox(text, Now()) : board_.Add(text, Now());
    return true;
  });
  if (added) {
    const auto where = board_.Whereabouts(Now());
    Report(Tr("Added to {0}", Utf(where.empty() ? TaskListName(id) : where)));
  }
  return added;
}

void MainFrame::ToggleTask(std::size_t row) {
  const DueTask task = board_.Rows().at(row).task;
  const bool same = !open_in_.empty() && FindOpen() == row;
  if (!CloseTask() || same) return;
  // What was written on closing the other one may have moved it.
  const auto& rows = board_.Rows();
  for (std::size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].kind != TaskRow::Kind::kTask || rows[i].task.id != task.id ||
        rows[i].task.task.source != task.task.source) {
      continue;
    }
    row = i;
    if (rows[i].task.task.line >= task.task.line) break;
  }
  Guard([&] {
    auto details = board_.Open(row);
    if (!details) {
      return Report(Tr("That task is not there any more"), /*warning=*/true);
    }
    open_in_ = task.id;
    const auto& due = task.task.due;
    board_panel_->Card().Open(std::move(*details),
                              due ? Utf(DateLabel(*due, Now())) : wxString());
    FillBoard(/*stay=*/true);
    board_panel_->Card().Focus();
  });
}

bool MainFrame::CloseTask() {
  if (open_in_.empty()) return true;
  TaskCard& card = board_panel_->Card();
  if (!card.Commit()) return false;
  const bool focused = card.IsDescendant(wxWindow::FindFocus());
  open_in_.clear();
  card.Forget();
  FillBoard(/*stay=*/true);
  if (focused) board_panel_->Focus();
  return true;
}

std::optional<std::size_t> MainFrame::FindOpen() {
  if (open_in_.empty()) return std::nullopt;
  TaskCard& card = board_panel_->Card();
  const auto task = board_.Again(open_in_, card.Seen());
  const auto row = task ? board_.RowOf(open_in_, *task) : std::nullopt;
  if (!row) return std::nullopt;
  const auto& due = board_.Rows()[*row].task.task.due;
  card.Update(*task, due ? Utf(DateLabel(*due, Now())) : wxString());
  return row;
}

std::optional<DetailOutcome> MainFrame::ChangeOpen(const TaskDetails& seen,
                                                   const DetailChange& change) {
  if (!documents_->SaveAll()) return std::nullopt;
  std::optional<DetailOutcome> outcome;
  Guard([&] {
    outcome = board_.Change(open_in_, seen, change, Now());
    Report("");
  });
  adopting_ = true;
  Guard([this] {
    documents_->Adopt();
  });
  adopting_ = false;
  return outcome;
}

void MainFrame::LoseTask(const wxString& typed) {
  open_in_.clear();
  RefreshSidebar();
  board_panel_->Focus();
  KeepTyped(typed);
}

void MainFrame::KeepTyped(const wxString& typed) {
  if (typed.empty() || !wxTheClipboard->Open()) {
    return Report(Tr("That task is not there any more"), /*warning=*/true);
  }
  wxTheClipboard->SetData(new wxTextDataObject(typed));
  wxTheClipboard->Close();
  Report(Tr("That task is not there any more. What you wrote can be pasted"),
         /*warning=*/true);
}

TaskCard::Handlers MainFrame::CardHandlers() {
  TaskCard::Handlers handlers;
  handlers.change = [this](const TaskDetails& seen,
                           const DetailChange& change) {
    return ChangeOpen(seen, change);
  };
  handlers.gone = [this](const wxString& typed) {
    LoseTask(typed);
  };
  handlers.date = [this] {
    if (const auto row = FindOpen()) MoveTask(*row);
  };
  handlers.note = [this] {
    const auto row = FindOpen();
    if (!row) return;
    const DueTask task = board_.Rows()[*row].task;
    if (CloseTask()) GoToTask(task);
  };
  handlers.undo = [this] {
    UndoTask();
  };
  handlers.close = [this] {
    CloseTask();
  };
  handlers.resized = [this] {
    if (board_open_ && !open_in_.empty()) FillBoard(/*stay=*/true);
  };
  return handlers;
}

void MainFrame::MoveTask(std::size_t row) {
  const auto before = board_.Rows().at(row).task.task.due;
  const auto answer = DateDialog(this, Now(), before).Ask();
  board_panel_->Focus();
  if (!answer) return;
  const bool moved = EditBoard([&] {
    return board_.Move(row, answer->due, Now());
  });
  const auto where = moved ? board_.Whereabouts(Now()) : std::string();
  if (!where.empty()) Report(Tr("Moved to {0}", Utf(where)));
}

void MainFrame::UndoTask() {
  EditBoard([this] {
    return board_.Undo(Now());
  });
}

void MainFrame::NewTaskCommand() {
  if (board_open_) return board_panel_->FocusField();
  Palette palette(this, Tr("Add a task, such as Pay rent friday 9pm"),
                  [](const wxString& query) {
                    std::vector<ListItem> items;
                    if (!query.Strip(wxString::both).empty()) {
                      items.push_back({ListItem::Kind::kCreate, query,
                                       Tr("Add \"{0}\"", query)});
                    }
                    return items;
                  });
  palette.Shrink(1);
  if (const auto choice = palette.Choose()) {
    AddTask(choice->key.utf8_string(), /*to_inbox=*/true);
  }
}

void MainFrame::NewListCommand() {
  Palette palette(this, Tr("Name the new list, e.g. House"),
                  [](const wxString& query) {
                    std::vector<ListItem> items;
                    if (!query.Strip(wxString::both).empty()) {
                      items.push_back({ListItem::Kind::kCreate, query,
                                       Tr("Create list \"{0}\"", query)});
                    }
                    return items;
                  });
  palette.Shrink(1);
  const auto choice = palette.Choose();
  if (!choice) return;
  Guard([&] {
    const auto id = workspace_.CreateTaskList(choice->key.utf8_string());
    ShowTasks({Scope::kNote, id});
    board_panel_->FocusField();
  });
}

void MainFrame::FileTaskCommand() {
  const auto row = board_open_ ? board_panel_->Current() : std::nullopt;
  if (!row) return Report(Tr("Choose a task first"));
  if (!board_.CanFile(*row)) {
    return Report(Tr("It is in a note, and stays there"));
  }
  std::map<std::string, std::string> ids;
  std::vector<std::string> names;
  for (const auto& entry : board_.Entries()) {
    if (!IsTaskList(entry.scope.id)) continue;
    ids[entry.name] = entry.scope.id;
    if (entry.scope.id != board_.Rows()[*row].task.id) {
      names.push_back(entry.name);
    }
  }
  Palette palette(
      this, Tr("Move to a list, or name a new one"),
      [&](const wxString& query) {
        std::vector<ListItem> items;
        const std::string wanted = query.utf8_string();
        for (const auto& name : FuzzyFilter(names, wanted)) {
          ListItem item;
          item.key = Utf(ids.at(name));
          item.label = Utf(name);
          item.icon = ids.at(name) == kInbox ? Icon::kInbox : Icon::kBullets;
          items.push_back(std::move(item));
        }
        if (!query.Strip(wxString::both).empty() && !ids.contains(wanted)) {
          items.push_back({ListItem::Kind::kCreate, Utf(ListId(wanted)),
                           Tr("Create list \"{0}\"", query)});
        }
        return items;
      });
  const auto choice = palette.Choose();
  board_panel_->Focus();
  if (!choice) return;
  const std::string id = choice->key.utf8_string();
  const bool moved = EditBoard([&] {
    return board_.File(*row, id, Now());
  });
  if (moved) Report(Tr("Moved to {0}", Utf(TaskListName(id))));
}

void MainFrame::DeleteTaskCommand() {
  const auto row = board_open_ ? board_panel_->Current() : std::nullopt;
  if (!row) return Report(Tr("Choose a task first"));
  const auto title = Utf(board_.Rows()[*row].title);
  const bool deleted = EditBoard([&] {
    return board_.Delete(*row, Now());
  });
  board_panel_->Focus();
  if (deleted) Report(Tr("Deleted {0}. Ctrl+Z brings it back", title));
}

void MainFrame::RenameList() {
  if (!OwnList(board_.Scope())) return;
  const std::string id = board_.Scope().id;
  const auto name = AskName(this, TaskListName(id));
  if (!name) return;
  const auto renamed = MoveNote(id, ListId(*name));
  if (renamed) ShowTasks({Scope::kNote, *renamed});
}

void MainFrame::TrashList() {
  if (!OwnList(board_.Scope())) return;
  TrashNote(board_.Scope().id);
  UpdateState();
}

void MainFrame::OpenList() {
  if (board_.Scope().kind != Scope::kNote) return;
  const std::string id = board_.Scope().id;
  Guard([&] {
    // The Inbox is there from its first task.
    if (!workspace_.Read(id)) workspace_.Create(id);
  });
  if (auto* document = OpenNote(id)) document->Focus();
}

void MainFrame::StepList(int step) {
  const auto& entries = board_.Entries();
  const auto now = std::find_if(entries.begin(), entries.end(),
                                [this](const TaskEntry& one) {
                                  return one.scope == board_.Scope();
                                }) -
                   entries.begin();
  const auto next = now + step;
  if (next < 0 || next >= std::ssize(entries)) return;
  ShowTasks(TaskScope(entries[static_cast<std::size_t>(next)].scope));
}

// The same letters as in the terminal.
bool MainFrame::BoardLetter(char letter) {
  const auto run = [this](CommandId id) {
    Run(CommandOf(id));
    return true;
  };
  switch (letter) {
    case 'A':
      board_panel_->FocusField();
      return true;
    case 'N':
      if (HomeOpen()) return run(CommandId::kNewNote);
      board_panel_->FocusField();
      return true;
    case 'M':
      return run(CommandId::kFileTask);
    case 'F':
      return run(CommandId::kNewList);
    case 'U':
      UndoTask();
      return true;
    case 'R':
      RenameList();
      return true;
    case 'D':
      TrashList();
      return true;
    case 'O':
      if (const auto row = board_panel_->Current()) {
        const DueTask task = board_.Rows()[*row].task;
        if (CloseTask()) GoToTask(task);
      } else {
        OpenList();
      }
      return true;
    default:
      return false;
  }
}

void MainFrame::TaskMenu(std::size_t row) {
  if (board_.Rows().at(row).kind != TaskRow::Kind::kTask) return;
  const DueTask task = board_.Rows()[row].task;
  std::vector<Choice> choices = {{Tr("Open"),
                                  [this, row] {
                                    ToggleTask(row);
                                  }},
                                 {Tr("Open in Its Note"),
                                  [this, task] {
                                    if (CloseTask()) GoToTask(task);
                                  }},
                                 {"", nullptr},
                                 {Tr("Set Date..."), [this, row] {
                                    MoveTask(row);
                                  }}};
  if (board_.CanFile(row)) {
    choices.push_back({Tr("Move Task to List..."), [this] {
                         FileTaskCommand();
                       }});
  }
  choices.push_back({"", nullptr});
  choices.push_back({Tr("Delete Task"), [this] {
                       DeleteTaskCommand();
                     }});
  Popup(choices);
}

void MainFrame::ListMenu(bool on_list) {
  std::vector<Choice> choices = {{Tr("New List..."), [this] {
                                    NewListCommand();
                                  }}};
  if (on_list && board_.Scope().kind == Scope::kNote) {
    choices.push_back({Tr("Open as a Note"), [this] {
                         OpenList();
                       }});
  }
  if (on_list && OwnList(board_.Scope())) {
    choices.push_back({"", nullptr});
    choices.push_back({Tr("Rename..."), [this] {
                         RenameList();
                       }});
    choices.push_back({Tr("Move to Trash"), [this] {
                         TrashList();
                       }});
  }
  Popup(choices);
}

}  // namespace mandua::gui
