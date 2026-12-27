// The Today view in the window: what its rows do to the notes.

#include "mandua/today.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "mandua/dates.h"

#include "desktop/date_dialog.h"
#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/today_panel.h"

namespace mandua::gui {

wxWindow* MainFrame::BuildToday(wxWindow* parent) {
  TodayPanel::Handlers handlers;
  handlers.tick = [this](std::size_t row) {
    EditToday([this, row] {
      return today_view_.Tick(row, Now());
    });
  };
  handlers.move = [this](std::size_t row) {
    MoveTask(row);
  };
  handlers.open = [this](std::size_t row) {
    const DueTask due = today_view_.Rows().at(row).task;
    auto* document = OpenNote(due.id);
    if (document == nullptr) return;
    if (document->Showing() == View::kReading) ShowAs(*document, View::kSource);
    document->Text().Uncover(EndOfTask(document->Text().Bytes(), due.task));
  };
  handlers.fold = [this] {
    today_view_.Fold(Now());
    today_->SetRows(today_view_.Rows());
  };
  handlers.add = [this](const std::string& text) {
    return EditToday([this, &text] {
      today_view_.Add(settings_.task_note, text, Now());
      return true;
    });
  };
  handlers.undo = [this] {
    UndoToday();
  };
  handlers.leave = [this] {
    LeaveToday();
  };
  today_ = new TodayPanel(parent, settings_, std::move(handlers));
  today_->Hide();
  return today_;
}

void MainFrame::TodayCommand() {
  if (today_open_) return LeaveToday();
  if (auto* document = Current()) document->Text().FinishDate();
  if (!documents_->SaveAll()) return;
  today_view_.Leave();
  today_open_ = true;
  workspace_.InvalidateIndex();
  RefreshToday();
  ShowCurrent();
  today_->Focus();
}

void MainFrame::LeaveToday() {
  if (!today_open_) return;
  today_open_ = false;
  today_view_.Leave();
  RefreshToday();
  ShowCurrent();
  if (auto* document = Current()) document->Focus();
}

void MainFrame::RefreshToday() {
  Guard([this] {
    const Moment now = Now();
    if (now.day != day_) documents_->RefreshDates();
    day_ = now.day;
    today_view_.Refresh(now);
    if (today_open_) today_->SetRows(today_view_.Rows());
    ListItem item;
    item.key = "today";
    item.label = Tr("Today");
    item.icon = Icon::kCalendarCheck;
    if (const auto count = today_view_.Count(); count > 0) {
      item.detail = wxString::Format("%zu", count);
    }
    today_row_->SetItems({item}, today_open_ ? item.key : wxString());
  });
}

bool MainFrame::EditToday(const std::function<bool()>& edit) {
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

void MainFrame::MoveTask(std::size_t row) {
  const auto before = today_view_.Rows().at(row).task.task.due;
  const auto answer = DateDialog(this, Now(), before).Ask();
  today_->Focus();
  if (!answer) return;
  EditToday([&] {
    return today_view_.Move(row, answer->due, Now());
  });
}

void MainFrame::UndoToday() {
  EditToday([this] {
    return today_view_.Undo(Now());
  });
}

}  // namespace mandua::gui
