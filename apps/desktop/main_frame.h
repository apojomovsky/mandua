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
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "mandua/commands.h"
#include "mandua/finder.h"
#include "mandua/note_order.h"
#include "mandua/pdf.h"
#include "mandua/recent_notes.h"
#include "mandua/saving_pause.h"
#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/server_setup.h"
#include "mandua/sync/status.h"
#include "mandua/tasks_view.h"
#include "mandua/trash_period.h"
#include "mandua/trash_view.h"
#include "mandua/workspace.h"

#include "desktop/bar.h"
#include "desktop/documents.h"
#include "desktop/file_manager.h"
#include "desktop/find_bar.h"
#include "desktop/icons.h"
#include "desktop/note_list.h"
#include "desktop/phone_dialog.h"
#include "desktop/question.h"
#include "desktop/sheet.h"
#include "desktop/task_card.h"
#include "desktop/top_row.h"
#include "desktop/tray.h"
#include "remind/notifier.h"

namespace mandua::gui {

class ServerDialog;
class SyncDialog;
class BoardPanel;
class TrashPanel;

/** @brief The application window: note tree on the left, tabs on the right. */
class MainFrame : public wxFrame {
 public:
  /** @brief Shows another notes directory instead of this one. */
  using Open = std::function<void(const std::filesystem::path& root)>;

  /** @brief Creates the window showing a notes directory.
   * @param root Notes directory.
   * @param open Called when the user chooses another one.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  MainFrame(const std::filesystem::path& root, Open open);

  /** @brief Shows the task of a notification, or what is due if there is none.
   * @param tag Tag of the notification; see Reminders.
   */
  void OpenReminder(const std::string& tag);

  /** @brief Begins to tell when tasks are due. */
  void StartReminding();

  /** @brief Leaves only the icon, without the window. */
  void StayHidden();

  /** @brief Ends the app, also when closing its window would not. */
  void QuitCommand();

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
    /** @brief Whether its keys are handled elsewhere, and only shown. */
    bool elsewhere;
    /** @brief What it does. */
    void (MainFrame::*run)();

    /** @brief Gets what the menu registers, possibly empty. */
    const char* Shortcut() const { return elsewhere ? "" : CommandKeys(id); }
  };

  /** @brief A context menu entry; an empty label is a separator. */
  using Choice = std::pair<wxString, std::function<void()>>;

  // The places, as they are in the top row.
  static constexpr std::size_t kHomePlace = 0;
  static constexpr std::size_t kNotesPlace = 1;
  static constexpr std::size_t kTasksPlace = 2;
  static constexpr std::size_t kNoPlace = 3;

  // Before the letter of a format, in what is shown.
  static constexpr const char* kFormatChord = "Ctrl+T ";

  // Who handles the keys of a command.
  static constexpr bool kInMenu = false;
  static constexpr bool kElsewhere = true;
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
  wxWindow* BuildBoard(wxWindow* parent);
  wxWindow* BuildLists(wxWindow* parent);
  // Shows the home or some tasks instead of the notes.
  void ShowBoard(const TaskScope& scope, bool focus = true);
  void ShowTasks(const TaskScope& scope, bool focus = true) {
    ShowBoard(scope, focus);
  }
  void LeaveBoard();
  void RefreshBoard();
  void FillBoard(bool stay);
  bool HomeOpen() const {
    return board_open_ && board_.Scope().kind == TaskScope::Kind::kHome;
  }
  void LeaveHome() {
    if (HomeOpen()) LeaveBoard();
  }
  void ArrangeSidebar();
  bool EditBoard(const std::function<bool()>& edit);
  void ActOnRow(std::size_t row);
  bool AddTask(const std::string& text, bool to_inbox);
  void MoveTask(std::size_t row);
  void UndoTask();
  void RenameList();
  void TrashList();
  void OpenList();
  void StepList(int step);
  bool BoardLetter(char letter);
  void TaskMenu(std::size_t row);
  void ListMenu(bool on_list);
  wxWindow* BuildTrash(wxWindow* parent);
  wxWindow* BuildTrashSide(wxWindow* parent);
  void RestyleTrash();
  void LeaveTrash();
  void ShowTrashIcon();
  void FillTrash(const std::string& key);
  void ShowTrashed();
  // The deletion that is selected, or nothing.
  std::string TrashedKey() const;
  void PickTrashed(const std::string& key, bool through);
  bool TrashKey(const wxKeyEvent& event);
  std::vector<TrashRow> ChosenTrash() const;
  std::string AfterChosenTrash() const;
  void RestoreFromTrash();
  void EraseFromTrash();
  void EmptyTrash();
  void EraseTrashed(const std::vector<TrashRow>& things,
                    const Question::Words& words);
  // Says something with a word to click, for as long as it is said.
  void Offer(const wxString& message, const wxString& word,
             std::function<void()> action);
  // Says what was moved to the trash, with a way back.
  void OfferUndo(const std::string& path, const std::string& deletion,
                 bool open);
  void TrashViewCommand();
  void HomeCommand();
  void NotesCommand();
  void TasksCommand();
  void NewTaskCommand();
  void NewListCommand();
  void FileTaskCommand();
  void DeleteTaskCommand();
  void GoToTask(const DueTask& due);
  // Opens a task under its row, or closes the one that is open.
  void ToggleTask(std::size_t row);
  // Writes what was typed in the open task, and closes it unless something is
  // left to be chosen.
  bool CloseTask();
  std::optional<DetailOutcome> ChangeOpen(const TaskDetails& seen,
                                          const DetailChange& change);
  void LoseTask(const wxString& typed);
  // Says that the task is gone, with what was typed in the clipboard.
  void KeepTyped(const wxString& typed);
  TaskCard::Handlers CardHandlers();
  // Index of the row of the open task.
  [[nodiscard]] std::optional<std::size_t> FindOpen();
  void CheckReminders();
  void SetDateCommand();
  void TableCommand();
  void EditTable(Document& document, std::size_t at);
  void ToggleTaskCommand();
  // The choice marked, counted from 0, is the present one.
  void Popup(const std::vector<Choice>& choices, int marked = -1);
  // Where the next one goes on the screen, if not at the pointer.
  wxPoint menu_place_ = wxDefaultPosition;

  void ApplyAppearance();
  void LayoutContent();
  static wxString Hint(CommandId id);
  void ChangeSettings();
  void RefreshSidebar();
  ListedNotes ListNotes(const std::string& query);
  // What is searched in the list; empty if nothing is.
  std::string Searched() const;
  // Shows the folders, or what was found, and returns the notes in it.
  std::vector<std::string> ShowNotes(const std::string& query);
  // What is highlighted, counted in characters instead of bytes.
  static std::vector<Span> Characters(const MarkedText& marked);
  std::vector<ListItem> TreeItems(const ListedNotes& listed);
  std::vector<ListItem> FoundItems(const std::string& query,
                                   const std::vector<std::string>& ids);
  // After a key in the search of the list.
  void SearchTyped();
  // Searches the list for something typed elsewhere.
  void SearchFor(const wxString& query);
  // Opens a row of the list, at the line found if it was searched.
  void OpenRow(const ListItem& item, bool preview);
  bool HandInTree() const;
  void SortNotesBy(const NoteOrderChoice& chosen);
  void ShowCurrent();
  // Marks the open notes that have several versions.
  void ShowVersions();
  void UpdateState();
  void Recount();
  void Report(const wxString& message, bool warning = false);
  // The note that commands act on, which none is while tasks are shown.
  Document* Current() const {
    return board_open_ || trash_open_ ? nullptr : documents_->Current();
  }
  Document* OpenNote(const std::string& id, bool preview = false);
  // Goes to the place before or after in the history.
  void Return(bool forward);
  std::optional<std::string> DropFolder(const ListItem& item,
                                        const wxPoint& point) const;
  void DragRow(const ListItem& item, const wxPoint& point);
  void DropRow(const ListItem& item, const wxPoint& point);
  void CreateNote(const std::string& name);
  void NewNote(const std::string& folder = "");
  void RenameNote(const std::string& id);
  // Gets its new name, unless it failed.
  std::optional<std::string> MoveNote(const std::string& id,
                                      const std::string& name);
  void RenameFolder(const std::string& path);
  void MoveFolder(const std::string& path, const std::string& name);
  void DeleteFolder(const std::string& path);
  void DuplicateNote(const std::string& id);
  void TrashNote(std::string id);
  std::vector<std::string> ChosenNotes() const;
  void MoveToFolder(const std::vector<std::string>& ids);
  void MoveNotes(const std::vector<std::string>& ids,
                 const std::string& folder);
  void ShowMove(const FolderMove& move);
  void TrashNotes(const std::vector<std::string>& ids);
  void RemoveRow(const ListItem& item);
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
  void OfferUnmake(const std::string& id, const std::string& origin);
  void ShowAs(Document& document, View view);
  Document* Editable();
  MarkdownView* ActiveReader();
  void CopyText(const wxString& text, const wxString& message);
  void SetZoom(int zoom);
  // Takes the theme that the system has now, if that is what was chosen.
  void FollowSystem();
  void AskSystem();
  void Find(bool forward);
  void OpenFind(bool replacing);
  void CloseFind();
  void MarkFound();
  void Replace(bool all);
  void ReloadExternalChanges();
  void StartSync();
  void ShowSync(const sync::AutoStatus& status);
  void ReadServer();
  void ShowConnection();
  void TellTaken();
  void RestoreTaken();
  // Synchronizes, or tells what is wrong if something is.
  void AskState();
  void SyncCommand();
  void ShowDevices(wxWindow* parent);
  bool GiveCode(wxWindow* parent);
  bool ConnectPhone(wxWindow* parent, PhoneDialog::Purpose purpose);
  bool AddComputer(wxWindow* parent);
  void AskAboutAway(wxWindow* parent);
  bool SetUpServer(wxWindow* parent, sync::ServerPurpose purpose);
  void FollowServer();
  void DevicesCommand() { ShowDevices(this); }
  void StartHere();
  void ChooseFolder();
  void RequestSync();
  void Insert(Document& document, const std::string& markdown);
  void AttachFiles(Document& document, const wxArrayString& files);
  bool PasteAttachment(Document& document);
  void InsertFileCommand();
  void KeepMaximized(bool maximized);
  // Whether the usual size of the window is within the screen.
  bool fits_ = true;
  void SaveLayout();
  void HandleShortcut(wxKeyEvent& event);
  void HandleClose(wxCloseEvent& event);
  // Whether closing the window leaves the app running. The first time it asks.
  bool Stays();
  // How things are, in the icon that stands for the window.
  void TellTray();
  // Shows the window again; on Linux, `token` lets it come to the front, if
  // any.
  void ComeBack(const std::string& token);
  std::string StateForTray() const;

  void NewNoteCommand() { NewNote(); }
  void NewFolderCommand() { NewFolder(); }
  void ContainingFolderCommand();
  void ExportPdfCommand();
  void SaveCopyCommand();
  void BringBackCopyCommand();
  std::optional<std::pair<std::filesystem::path, pdf::Profile>> AskExport(
      const std::string& id);
  void AboutCommand();
  void SaveCommand();
  void RenameCommand();
  void DuplicateCommand();
  void MoveToFolderCommand();
  void OtherVersionCommand();
  void KeepVersionCommand();
  void TrashCommand();
  void RestoreCommand();
  void CloseTabCommand();
  void CloseOthersCommand();
  void CloseRightCommand();
  void CloseAllCommand();
  void ReopenCommand();
  void UndoCommand();
  void RedoCommand();
  void CutCommand();
  void CopyCommand();
  void PasteCommand();
  void SelectAllCommand();
  void FindCommand();
  void ReplaceCommand();
  void SearchCommand();
  void CopyPathCommand();
  void PaletteCommand();
  void ToggleSidebarCommand();
  void FocusSidebarCommand();
  void CollapseAllCommand();
  void SortNotesCommand();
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
  void BackCommand() { Return(/*forward=*/false); }
  void ForwardCommand() { Return(/*forward=*/true); }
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
  Open open_;
  Workspace workspace_;
  Settings settings_;
  TasksView board_;
  // The day that dates were named on.
  Day day_;
  std::unique_ptr<wxEventFilter> wheel_;
  wxSplitterWindow* splitter_ = nullptr;
  wxWindow* sidebar_ = nullptr;
  wxWindow* content_ = nullptr;
  wxTextCtrl* search_ = nullptr;
  NoteList* tree_ = nullptr;
  // What the sidebar has for notes, and for tasks.
  wxWindow* notes_side_ = nullptr;
  wxWindow* lists_side_ = nullptr;
  Bar* lists_title_ = nullptr;
  NoteList* lists_ = nullptr;
  // The buttons of both.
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
  BoardPanel* board_panel_ = nullptr;
  // Whether the home or the tasks are shown, and not the notes.
  bool board_open_ = false;
  // The note of the task that is open in its place.
  std::string open_in_;
  // The trash, which has a sidebar of its own too.
  bool trash_open_ = false;
  std::vector<TrashRow> trash_;
  std::set<std::string> trash_picked_;
  std::string trash_anchor_;
  TrashPanel* trash_panel_ = nullptr;
  wxWindow* trash_side_ = nullptr;
  Bar* trash_title_ = nullptr;
  wxButton* trash_empty_ = nullptr;
  wxTextCtrl* trash_search_ = nullptr;
  NoteList* trash_list_ = nullptr;
  wxStaticText* trash_about_ = nullptr;
  IconButton* trash_button_ = nullptr;
  IconButton* corner_settings_ = nullptr;
  IconButton* sort_button_ = nullptr;
  // What the message that is shown offers.
  wxString offered_;
  wxString offer_word_;
  // Set while notes that were changed there are brought up to date.
  bool adopting_ = false;
  // The choices of a new folder, over the empty state.
  // Open while a server is being set up.
  SyncDialog* sync_dialog_ = nullptr;
  ServerDialog* server_dialog_ = nullptr;
  // Goes on with its window closed.
  std::unique_ptr<sync::ServerSetup> server_setup_;
  wxWindow* backlinks_ = nullptr;
  Bar* backlinks_title_ = nullptr;
  NoteList* backlink_list_ = nullptr;
  FindBar* find_bar_ = nullptr;
  // The note that was being read when finding began, to go back.
  std::string read_;
  wxTimer autosave_;
  SavingPause saving_pause_;
  wxTimer recount_;
  wxTimer clock_;
  DailyTrashCheck trash_check_;
  // Notes changed on disk while a dialog or a menu was open.
  bool reload_later_ = false;
#ifdef __WXGTK__
  bool asked_again_ = false;
#endif
  std::size_t words_ = 0;
  wxString message_;
  bool warning_ = false;
  // How many each note has, if several.
  std::map<std::string, std::size_t> versions_;
  // What is not saved, and why.
  wxString trouble_;
  wxString notice_;
  // Deletions by other devices that the notice offers to restore.
  std::vector<std::string> taken_;
  // What other devices deleted, and the notes that closed since then.
  std::vector<sync::Removal> removals_;
  std::vector<std::string> closed_;
  std::set<std::string> collapsed_;
  // The list as it was last shown, and whether it is to be put in order once
  // nobody points at it.
  struct {
    std::vector<std::string> ids;
    bool waits = false;
    // Whether it is by date, and the note that took its place last.
    bool dated = false;
    std::string saved;
    // What was searched, and how far the folders were scrolled before.
    std::string query;
    int top = 0;
  } listed_;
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
  std::unique_ptr<remind::Notifier> notifier_;
#ifndef __WXGTK__
  std::unique_ptr<Listener> listener_;
#endif
  // Only while the window is closed.
  std::unique_ptr<Tray> tray_;
  // The app was asked to end, and not only to close its window.
  bool quitting_ = false;
};

}  // namespace mandua::gui
