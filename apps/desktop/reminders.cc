// The reminders of tasks in the window, which are for Linux only so far.

#include "mandua/reminders.h"

#include <string>

#include "mandua/tasks.h"

#include "desktop/main_frame.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>

#include "remind/notifier.h"
#endif

namespace mandua::gui {

void MainFrame::GoToTask(const DueTask& due) {
  auto* document = OpenNote(due.id);
  if (document == nullptr) return;
  if (document->Showing() == View::kReading) ShowAs(*document, View::kSource);
  document->Text().Uncover(EndOfTask(document->Text().Bytes(), due.task));
}

void MainFrame::OpenReminder(const std::string& tag) {
  const auto task = Reminders(workspace_).Find(tag);
  if (task) return GoToTask(*task);
  if (!board_open_ || HomeOpen()) ShowTasks({});
}

#ifdef __WXGTK__

void MainFrame::StartReminding() {
  remind::Handlers handlers;
  handlers.save = [this] {
    return documents_->SaveAll();
  };
  handlers.changed = [this] {
    ReloadExternalChanges();
  };
  handlers.open = [this](const std::string& tag, const std::string& token) {
    auto* window = GTK_WINDOW(GetHandle());
    // Without what the desktop gave, it may not let the window come forward.
    if (!token.empty()) gtk_window_set_startup_id(window, token.c_str());
    if (IsIconized()) Iconize(false);
    gtk_window_present(window);
    OpenReminder(tag);
  };
  notifier_ = std::make_unique<remind::Notifier>(workspace_, remind::Role::kApp,
                                                 std::move(handlers));
}

void MainFrame::CheckReminders() {
  if (notifier_) notifier_->Check();
}

#else

void MainFrame::StartReminding() {}

void MainFrame::CheckReminders() {}

#endif

}  // namespace mandua::gui
