#pragma once

#include <wx/eventfilter.h>
#include <wx/frame.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/timer.h>

#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "mandua/commands.h"
#include "mandua/pdf.h"
#include "mandua/recent_notes.h"
#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/status.h"
#include "mandua/today.h"
#include "mandua/workspace.h"

#include "desktop/bar.h"
#include "desktop/documents.h"
#include "desktop/file_manager.h"
#include "desktop/icons.h"
#include "desktop/note_list.h"
#include "desktop/sheet.h"
#include "desktop/top_row.h"

#ifdef __WXGTK__
#include "remind/notifier.h"
#endif

namespace mandua::gui {

class SyncDialog;
class TodayPanel;

/** @brief The application window: note tree on the left, tabs on the right. */
class MainFrame : public wxFrame {
 public:
  /** @brief Creates the window showing a notes directory.
   * @param root Notes directory.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  explicit MainFrame(const std::filesystem::path& root);

  /** @brief Shows the task of a notification, or what is due if there is none.
   * @param tag Tag of the notification; see Reminders.
   */
  void OpenReminder(const std::string& tag);

  /** @brief Begins to tell when tasks are due. */
  void StartReminding();

  /** @brief Asks for another name.
   * @param parent Window to ask over.
   * @param current Name it has.
   * @return New name, or an empty optional if it stays.
   */
  static std::optional<std::string> AskName(wxWindow* parent,
                                            const std::string& current);

 private:
  /** @brief One entry of the menu bar and the command palette. */
  struct Command {
    /** @brief Which one. */
    CommandId id;
    /** @brief Shortcut registered by the menu, possibly empty. */
    const char* shortcut;
    /** @brief Shortcut handled elsewhere, only shown, possibly empty. */
    const char* keys;
    /** @brief What it does. */
    void (MainFrame::*run)();
  };

  /** @brief A context menu entry; an empty label is a separator. */
  using Choice = std::pair<wxString, std::function<void()>>;

  // Before the letter of a format, in what is shown.
  static constexpr const char* kFormatChord = "Ctrl+T ";

  static std::span<const Command> Commands();
  // The letters that go after it, with what they do.
  static wxString FormatKeys();
  void RunFormat(int key);
  static wxString Title(const Command& command);
  static const Command& CommandOf(CommandId id);
  [[nodiscard]] bool IsOn(CommandId id) const;
  static const Command* CommandNamed(const wxString& title);
  static std::vector<ListItem> CommandItems(const std::string& query);
  static bool AsksForCommands(const wxKeyEvent& key);
  void OpenPalette(const wxString& initial);
  void Peek(MarkdownView& view, const ListItem& item);
  void BuildMenus();
  void Run(const Command& command);
  void CopyOrPaste(bool paste);
  void RunTyped(const TypedCommand& typed);
  wxWindow* BuildSidebar(wxWindow* parent);
  wxWindow* BuildContent(wxWindow* parent);
  wxWindow* BuildEmptyState(wxWindow* parent);
  wxWindow* BuildBacklinks(wxWindow* parent);
  void RefreshBacklinks();
  wxWindow* BuildToday(wxWindow* parent);
  void RefreshToday();
  void LeaveToday();
  bool EditToday(const std::function<bool()>& edit);
  void MoveTask(std::size_t row);
  void UndoToday();
  void TodayCommand();
  void GoToTask(const DueTask& due);
  void CheckReminders();
  void SetDateCommand();
  void ToggleTaskCommand();
  void Popup(const std::vector<Choice>& choices);

  void ApplyAppearance();
  void LayoutContent();
  static wxString Hint(CommandId id);
  void ChangeSettings();
  void RefreshSidebar();
  void ShowCurrent();
  void UpdateState();
  void Recount();
  void Report(const wxString& message, bool warning = false);
  // The note that commands act on, which none is while Today is shown.
  Document* Current() const {
    return today_open_ ? nullptr : documents_->Current();
  }
  Document* OpenNote(const std::string& id, bool preview = false);
  std::optional<std::string> DropFolder(const ListItem& item,
                                        const wxPoint& point) const;
  void DragRow(const ListItem& item, const wxPoint& point);
  void DropRow(const ListItem& item, const wxPoint& point);
  void CreateNote(const std::string& name);
  void NewNote(const std::string& folder = "");
  void RenameNote(const std::string& id);
  void MoveNote(const std::string& id, const std::string& name);
  void RenameFolder(const std::string& path);
  void MoveFolder(const std::string& path, const std::string& name);
  void DeleteFolder(const std::string& path);
  void DuplicateNote(const std::string& id);
  void TrashNote(std::string id);
  void CopyPath(const std::string& id);
  void NewFolder(const std::string& folder = "");
  void RemoveFolder(const std::string& path);
  void Reveal(const std::string& path, gui::Reveal how);
  void ShowNote(const std::string& id) {
    Reveal(id + ".md", gui::Reveal::kContaining);
  }
  void CloseTabs(const std::vector<Document*>& tabs);
  void Activate(const ListItem& item);
  void SidebarMenu(const ListItem* item);
  void TabMenu(Document& document);
  void EditorMenu(Document& document);
  void ReaderMenu(Document& document);
  void Follow(Document& from, const std::string& target);
  void ShowAs(Document& document, View view);
  Document* Editable();
  MarkdownView* ActiveReader();
  void CopyText(const wxString& text, const wxString& message);
  void SetZoom(int zoom);
  void Find(bool forward);
  void ReloadExternalChanges();
  void StartSync();
  void ShowSync(const sync::AutoStatus& status);
  void ReadServer();
  void ShowConnection();
  void SyncCommand();
  void SetUpSync(wxWindow* parent);
  void SetUpSyncCommand() { SetUpSync(this); }
  void AddDeviceCommand();
  void DevicesCommand();
  void StartFresh();
  void OfferSetup();
  void RequestSync();
  void Insert(Document& document, const std::string& markdown);
  void AttachFiles(Document& document, const wxArrayString& files);
  bool PasteAttachment(Document& document);
  void InsertFileCommand();
  void SaveLayout();
  void HandleShortcut(wxKeyEvent& event);
  void HandleClose(wxCloseEvent& event);

  void NewNoteCommand() { NewNote(); }
  void NewFolderCommand() { NewFolder(); }
  void ContainingFolderCommand();
  void ExportPdfCommand();
  std::optional<std::pair<std::filesystem::path, pdf::Profile>> AskExport(
      const std::string& id);
  void AboutCommand();
  void SaveCommand();
  void RenameCommand();
  void DuplicateCommand();
  void TrashCommand();
  void RestoreCommand();
  void CloseTabCommand();
  void CloseOthersCommand();
  void CloseRightCommand();
  void CloseAllCommand();
  void ReopenCommand();
  void QuitCommand() { Close(); }
  void UndoCommand();
  void RedoCommand();
  void CutCommand();
  void CopyCommand();
  void PasteCommand();
  void SelectAllCommand();
  void FindCommand();
  void SearchCommand();
  void CopyPathCommand();
  void PaletteCommand();
  void ToggleSidebarCommand();
  void FocusSidebarCommand();
  void SplitRightCommand();
  void SplitDownCommand();
  void NextPaneCommand();
  void ZoomInCommand() { SetZoom(settings_.zoom + 1); }
  void ZoomOutCommand() { SetZoom(settings_.zoom - 1); }
  void ZoomResetCommand() { SetZoom(0); }
  void VimCommand();
  void ThemeCommand();
  void SettingsCommand();
  void QuickOpenCommand();
  void NextTabCommand();
  void PreviousTabCommand();
  void MoveTabLeftCommand() { documents_->MoveTab(-1); }
  void MoveTabRightCommand() { documents_->MoveTab(1); }
  void RevealCommand();
  void ApplyFormat(markdown::Format format);
  template <markdown::Format format>
  void FormatCommand() {
    ApplyFormat(format);
  }
  void LivePreviewCommand();
  void FormatBarCommand();
  void PreviewCommand();
  void SidePreviewCommand();
  void DiagramsCommand();
  void FollowLinkCommand();
  void ToggleBacklinksCommand();

  /** @brief Runs an action, reporting what it throws. */
  template <typename Action>
  void Guard(Action action) {
    try {
      action();
    } catch (const std::exception& error) {
      Report(wxString::FromUTF8(error.what()), /*warning=*/true);
    }
  }

  std::filesystem::path root_;
  Workspace workspace_;
  Settings settings_;
  TodayView today_view_;
  // The day that dates were named on.
  Day day_;
  std::unique_ptr<wxEventFilter> wheel_;
  wxSplitterWindow* splitter_ = nullptr;
  wxWindow* sidebar_ = nullptr;
  wxWindow* content_ = nullptr;
  wxTextCtrl* search_ = nullptr;
  NoteList* tree_ = nullptr;
  // Opens Today, over the notes.
  NoteList* today_row_ = nullptr;
  wxWindow* line_ = nullptr;
  // The buttons of the sidebar.
  std::vector<IconButton*> tools_;
  // The connection, at the end of the sidebar.
  Bar* foot_ = nullptr;
  std::unique_ptr<TopRow> top_;
  Sheet* sheet_ = nullptr;
  // Between the sheet and the edge, where the divider is otherwise.
  wxSizerItem* margin_ = nullptr;
  Bar* status_ = nullptr;
  Documents* documents_ = nullptr;
  wxWindow* empty_ = nullptr;
  TodayPanel* today_ = nullptr;
  bool today_open_ = false;
  // Set while notes that Today changed are brought up to date.
  bool adopting_ = false;
  // The choices of a new folder, over the empty state.
  wxWindow* welcome_ = nullptr;
  // Open while a server is being set up.
  SyncDialog* sync_dialog_ = nullptr;
  wxWindow* backlinks_ = nullptr;
  Bar* backlinks_title_ = nullptr;
  NoteList* backlink_list_ = nullptr;
  wxWindow* find_bar_ = nullptr;
  wxStaticText* found_ = nullptr;
  wxTextCtrl* find_ = nullptr;
  wxTimer autosave_;
  wxTimer recount_;
  wxTimer clock_;
  std::size_t words_ = 0;
  wxString message_;
  bool warning_ = false;
  wxString notice_;
  std::set<std::string> collapsed_;
  bool chord_ = false;
  // After Ctrl+T, until the next key.
  bool formatting_ = false;
  // What the last contact with the server was like.
  sync::AutoStatus connection_;
  // Address of the server; empty if there is none.
  wxString server_;
  sync::SyncNews news_;
  NoteVisits visits_;
  // The message that goes away by itself.
  wxString passing_;
  // Last, so that it stops before what it reports to goes away.
  std::unique_ptr<sync::AutoSync> sync_;
#ifdef __WXGTK__
  std::unique_ptr<remind::Notifier> notifier_;
#endif
};

}  // namespace mandua::gui
