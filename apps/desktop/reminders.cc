// The reminders of tasks in the window.

#include "mandua/reminders.h"

#include <string>

#include "mandua/tasks.h"

#include "desktop/main_frame.h"
#include "desktop/tray.h"
#include "remind/notifier.h"

namespace mandua::gui {

void MainFrame::GoToTask(const DueTask& due) {
  auto* document = OpenNote(due.id);
  if (document == nullptr) return;
  if (document->Showing() == View::kReading) ShowAs(*document, View::kSource);
  documents_->GoTo(*document, EndOfTask(document->Text().Bytes(), due.task));
}

void MainFrame::OpenReminder(const std::string& tag) {
  const auto task = Reminders(workspace_).Find(tag);
  if (task) return GoToTask(*task);
  if (!board_open_ || HomeOpen()) ShowTasks({});
}

void MainFrame::StartReminding() {
#ifndef __WXGTK__
  // On Linux, what reminds hears it.
  listener_ = std::make_unique<Listener>(root_, [this](const std::string& tag) {
    // Later, as the one that was started waits for the answer.
    CallAfter([this, tag] {
      ComeBack("");
      if (!tag.empty()) OpenReminder(tag);
    });
  });
#endif
  remind::Handlers handlers;
  handlers.save = [this] {
    return documents_->SaveAll();
  };
  handlers.changed = [this] {
    ReloadExternalChanges();
  };
  handlers.open = [this](const std::string& tag, const std::string& token) {
    ComeBack(token);
    // Without one, the app was opened again and not a notification.
    if (!tag.empty()) OpenReminder(tag);
  };
  notifier_ = std::make_unique<remind::Notifier>(workspace_, remind::Role::kApp,
                                                 std::move(handlers));
}

void MainFrame::CheckReminders() {
  if (notifier_) notifier_->Check();
}

}  // namespace mandua::gui
