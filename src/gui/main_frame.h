#pragma once

#include <wx/frame.h>
#include <wx/textctrl.h>
#include <wx/timer.h>

#include <filesystem>
#include <set>
#include <string>

#include "gui/bar.h"
#include "gui/editor.h"
#include "gui/note_list.h"
#include "mandua/edit_session.h"
#include "mandua/settings.h"
#include "mandua/workspace.h"

namespace mandua::gui {

/** @brief The application window: note tree on the left, editor on the right.
 */
class MainFrame : public wxFrame {
 public:
  /** @brief Creates the window showing a notes directory.
   * @param root Notes directory.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  explicit MainFrame(const std::filesystem::path& root);

 private:
  wxWindow* BuildSidebar();
  wxWindow* BuildContent();
  void RefreshSidebar();
  void ShowNote();
  void UpdateState();
  void Recount();
  void Report(const wxString& message, bool warning = false);
  bool Save();
  bool OpenNote(const std::string& id);
  void CreateNote(const std::string& name);
  void TrashNote(const std::string& id);
  void QuickOpen();
  void NewNote();
  void ShowSettings();
  void Activate(const ListItem& item);
  void ReloadExternalChanges();
  void HandleShortcut(wxKeyEvent& event);
  void HandleClose(wxCloseEvent& event);

  template <typename Action>
  void Guard(Action action);

  std::filesystem::path root_;
  Workspace workspace_;
  EditSession session_;
  Settings settings_;
  wxWindow* sidebar_ = nullptr;
  wxTextCtrl* search_ = nullptr;
  NoteList* tree_ = nullptr;
  Bar* header_ = nullptr;
  Bar* status_ = nullptr;
  Editor* editor_ = nullptr;
  wxWindow* empty_ = nullptr;
  wxWindow* page_ = nullptr;
  wxTimer autosave_;
  wxTimer recount_;
  std::size_t words_ = 0;
  wxString notice_;
  std::set<std::string> collapsed_;
  bool loading_ = false;
};

}  // namespace mandua::gui
