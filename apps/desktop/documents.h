#pragma once

#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/timer.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "mandua/edit_session.h"
#include "mandua/note_history.h"
#include "mandua/pane_layout.h"
#include "mandua/scroll_motion.h"
#include "mandua/settings.h"
#include "mandua/workspace.h"

#include "desktop/editor.h"
#include "desktop/format_bar.h"
#include "desktop/frames.h"
#include "desktop/markdown_view.h"
#include "desktop/version_bar.h"

namespace mandua::gui {

class TabPane;

/** @brief How a tab shows its note. */
enum class View {
  /** @brief The editor. */
  kSource,
  /** @brief The formatted text. */
  kReading,
  /** @brief Both side by side. */
  kSplit,
};

/** @brief The contents of one tab: a note being edited. */
class Document : public wxPanel {
 public:
  /** @brief Creates the page for an open note.
   * @param parent Pane holding the tab.
   * @param session Session holding the note.
   * @param settings Preferences; must outlive the page.
   * @param root Notes directory.
   */
  Document(wxWindow* parent, EditSession session, const Settings& settings,
           std::filesystem::path root);

  /** @brief Applies preferences and the current theme. */
  void Restyle();

  /** @brief Replaces the editor's text with the session's. */
  void Load();

  /** @brief Chooses how the note is shown.
   * @param view New value.
   */
  void SetView(View view);

  /** @brief Shows a place of the note, however it is shown, with the cursor
   * there.
   * @param position Byte of the note.
   */
  void GoTo(std::size_t position);

  /** @brief Gets the place that the user has in sight, however it is shown.
   * @return Byte of the note: that of the cursor if it shows.
   */
  [[nodiscard]] std::size_t InSight();

  /** @brief Gets how the note is shown.
   * @return Current view.
   */
  [[nodiscard]] View Showing() const { return view_; }

  /** @brief Brings the formatting row up to date.
   * @param current Whether this is the note that commands act on.
   */
  void UpdateFormats(bool current);

  /** @brief Tells how many versions the note has; see CountVersions().
   * @param count How many, or 0.
   */
  void SetVersions(std::size_t count);

  /** @brief Sets what the line about versions does.
   * @param choose Called with whether to keep this one, instead of seeing
   * another.
   */
  void OnVersions(std::function<void(bool keep)> choose) {
    choose_ = std::move(choose);
  }

  /** @brief Tells which wiki links lead to no note.
   * @param targets Their targets, as Workspace::MissingLinks gives them.
   */
  void SetMissing(const std::set<std::string>& targets);

  /** @brief Brings the formatted text up to date, if shown. */
  void Render();

  /** @brief Gets the formatted view.
   * @return View, or `nullptr` if it was never shown.
   */
  MarkdownView* Reader() { return reader_; }

  /** @brief Focuses the editor, or the formatted text when reading. */
  void Focus();

  /** @brief Why it could not be saved the last time; empty if it could. */
  std::string trouble;

  /** @brief Tells whether the keyboard is in this page.
   * @return True if the editor or formatted text has the focus.
   */
  [[nodiscard]] bool Focused() const;

  /** @brief Sets what the formatted view reports; call before SetView.
   * @param follow Receives the target of a clicked link.
   * @param menu Called for a context menu.
   */
  void SetReaderHandlers(std::function<void(const std::string&)> follow,
                         std::function<void()> menu) {
    follow_ = std::move(follow);
    menu_ = std::move(menu);
  }

  /** @brief Sets what asks for the date of a task.
   * @param ask Called by a button and by a click on a date.
   */
  void OnSetDate(std::function<void()> ask) { set_date_ = std::move(ask); }

  /** @brief Sets what opens the form of a table.
   * @param edit Receives a place in the note, from a button or a click.
   */
  void OnTable(std::function<void(std::size_t)> edit) {
    edit_table_ = std::move(edit);
  }

  /** @brief Sets what asks for a file to insert.
   * @param ask Called by a button.
   */
  void OnInsertFile(std::function<void()> ask) { insert_ = std::move(ask); }

  /** @brief Gets the note's identifier.
   * @return Identifier.
   */
  [[nodiscard]] const std::string& Id() const { return session_.Id(); }

  /** @brief Gets the editing session.
   * @return Session.
   */
  EditSession& Session() { return session_; }

  /** @brief Gets the editor.
   * @return Editor.
   */
  Editor& Text() { return *editor_; }

  /** @brief Tells whether the tab is a reusable preview.
   * @return True until the note is edited or explicitly opened.
   */
  [[nodiscard]] bool Preview() const { return preview_; }

  /** @brief Marks the tab as a preview or keeps it.
   * @param preview New value.
   */
  void SetPreview(bool preview) { preview_ = preview; }

  /** @brief Tells whether the editor is being filled by Load.
   * @return True during Load.
   */
  [[nodiscard]] bool Loading() const { return loading_; }

 private:
  void PlaceFormats();
  // Room above formatted text.
  int Above() const;

  EditSession session_;
  const Settings& settings_;
  std::filesystem::path root_;
  wxSizer* views_ = nullptr;
  wxSizerItem* gap_ = nullptr;
  VersionBar* versions_;
  FormatBar* formats_;
  SmoothView* editor_view_;
  Editor* editor_;
  wxWindow* divider_ = nullptr;
  SmoothView* reader_view_ = nullptr;
  MarkdownView* reader_ = nullptr;
  std::set<std::string> missing_;
  // Where the formatted text was when it was shown.
  int reader_start_ = 0;
  std::function<void(const std::string&)> follow_;
  std::function<void()> menu_;
  std::function<void()> set_date_;
  std::function<void()> insert_;
  std::function<void(std::size_t)> edit_table_;
  std::function<void(bool keep)> choose_;
  View view_ = View::kSource;
  bool preview_ = false;
  bool loading_ = false;
};

/** @brief The open notes, in tabbed panes that split freely.
 *
 * There is always at least one pane, and only a lone pane may be empty.
 */
class Documents : public wxPanel {
 public:
  /** @brief Reactions of the window; all must be set. */
  struct Handlers {
    /** @brief Another tab became current, or none is left. */
    std::function<void()> switched;
    /** @brief The cursor, mode or saved state of the current note changed. */
    std::function<void()> changed;
    /** @brief A note was typed in. */
    std::function<void()> edited;
    /** @brief Saving found changes made elsewhere and wrote a copy. */
    std::function<void(const std::string& id, const std::string& copy)>
        conflict;
    /** @brief A note was saved; not told for what had not changed. */
    std::function<void(const std::string& id)> saved;
    /** @brief A note could not be saved, or could at last; see Trouble(). */
    std::function<void()> trouble;
    /** @brief A task that repeats was done, and comes again on that date. */
    std::function<void(const Due& next)> again;
    /** @brief The user asked to close a tab. */
    std::function<void(Document&)> close;
    /** @brief Vim asked for a command about the current tab. */
    std::function<void(const TypedCommand&)> command;
    /** @brief A context menu was requested for a tab. */
    std::function<void(Document&)> tab_menu;
    /** @brief A context menu was requested in an editor. */
    std::function<void(Document&)> editor_menu;
    /** @brief A link was clicked; wiki links start with `wiki:`. */
    std::function<void(Document&, const std::string& target)> follow;
    /** @brief A context menu was requested in the formatted text. */
    std::function<void(Document&)> reader_menu;
    /** @brief Paste in an editor; true if it added files instead of text. */
    std::function<bool(Document&)> paste;
    /** @brief Files were dropped on an editor. */
    std::function<void(Document&, const wxArrayString& files)> drop;
    /** @brief The user cancelled a drag. */
    std::function<void()> drag_cancelled;
    /** @brief The current note was asked for formatted, or beside its text. */
    std::function<void(bool side)> preview;
    /** @brief Another version of the note was asked for, or to keep it. */
    std::function<void(Document&, bool keep)> version;
    /** @brief The date of a task of the current note was asked for. */
    std::function<void()> set_date;
    /** @brief The form of a table was asked for, at a place of a note. */
    std::function<void(Document&, std::size_t at)> table;
    /** @brief A file to insert in the current note was asked for. */
    std::function<void()> insert;
  };

  /** @brief Creates an area with no tabs.
   * @param parent Owning window.
   * @param workspace Notes to edit; must outlive the area.
   * @param settings Preferences; must outlive the area.
   */
  Documents(wxWindow* parent, Workspace& workspace, const Settings& settings);

  ~Documents() override;

  /** @brief Sets the handlers; replace them with an empty set before closing.
   * @param handlers New handlers.
   */
  void SetHandlers(Handlers handlers) { handlers_ = std::move(handlers); }

  /** @brief Shows a note, opening a tab if it has none.
   * @param id Note identifier.
   * @param preview Whether to use the reusable preview tab.
   * @return The tab, or `nullptr` if the note is absent.
   * @throws std::runtime_error if the note cannot be read.
   */
  Document* Open(const std::string& id, bool preview);

  /** @brief Shows a place of the note that Open has just shown.
   * @param document What it returned.
   * @param position Byte of the note.
   */
  void GoTo(Document& document, std::size_t position);

  /** @brief Returns to a place that was left by a jump; see NoteHistory.
   *
   * A note that was closed opens again.
   * @param forward Whether to go forward again, instead of back.
   * @return The tab, or `nullptr` if there is nowhere to go.
   * @throws std::runtime_error if the note cannot be read.
   */
  Document* Return(bool forward);

  /** @brief Gets the current tab.
   * @return Tab, or `nullptr` when none is open.
   */
  [[nodiscard]] Document* Current() const;

  /** @brief Gets the tab showing a note.
   * @param id Note identifier.
   * @return Tab, or `nullptr`.
   */
  [[nodiscard]] Document* FindNote(const std::string& id) const;

  /** @brief Gets every open tab.
   * @return Tabs pane by pane, from left to right and top to bottom.
   */
  [[nodiscard]] std::vector<Document*> All() const;

  /** @brief Gets which notes are open.
   * @return Their ids.
   */
  [[nodiscard]] std::vector<std::string> Ids() const;

  /** @brief Gets the tabs sharing a pane, from left to right.
   * @param document Any tab of the pane.
   * @return Tabs of the pane.
   */
  [[nodiscard]] std::vector<Document*> Pane(Document& document) const;

  /** @brief Shows a tab and focuses its editor.
   * @param document Tab to show.
   */
  void ShowTab(Document& document);

  /** @brief Writes a note if it has unsaved edits.
   * @param document Tab to save.
   * @return False if writing failed.
   */
  bool Save(Document& document);

  /** @brief Tells which note could not be saved the last time, and why.
   * @return Sentence, or nothing if all could.
   */
  [[nodiscard]] std::string Trouble() const;

  /** @brief Writes every unsaved note.
   * @return False if any write failed.
   */
  bool SaveAll();

  /** @brief Finds the links of the notes in sight that lead to no note, to show
   * them so.
   */
  void MarkMissing();

  /** @brief Saves and closes a tab.
   * @param document Tab to close.
   * @return False if it stays open because saving failed.
   */
  bool Close(Document& document);

  /** @brief Closes a tab without saving.
   * @param document Tab to close.
   */
  void Discard(Document& document);

  /** @brief Opens the most recently closed note again. */
  void Reopen();

  /** @brief Tells whether a note was closed, to open it again.
   * @return True if there is one.
   */
  [[nodiscard]] bool CanReopen() const { return !closed_.empty(); }

  /** @brief Moves the current tab to a new pane, if its pane has others.
   * @param side Side of the pane that gets the new one.
   */
  void SplitCurrent(DropZone side);

  /** @brief Highlights where a dragged note would land.
   * @param id Note identifier.
   * @param point Pointer position on the screen.
   */
  void DragNote(const std::string& id, const wxPoint& point);

  /** @brief Keeps a drag going while nothing here is its target.
   * @return False if the user cancelled it.
   */
  bool DragElsewhere();

  /** @brief Opens or moves a note where it was dropped.
   * @param id Note identifier.
   * @param point Pointer position on the screen.
   * @throws std::runtime_error if the note cannot be read.
   */
  void DropNote(const std::string& id, const wxPoint& point);

  /** @brief Forgets an interrupted drag. */
  void EndDrag();

  /** @brief Ignores the rest of the current drag.
   * @return False if nothing is being dragged.
   */
  bool CancelDrag();

  /** @brief Describes the open notes and their panes.
   * @return Arrangement to restore later.
   */
  [[nodiscard]] Session State() const;

  /** @brief Opens notes in the panes they were in; call once, when empty.
   *
   * Notes that no longer exist are skipped.
   * @param session Earlier arrangement.
   * @throws std::runtime_error if a note cannot be read, after opening the
   * others.
   */
  void Restore(const Session& session);

  /** @brief Shows a neighbour of the current tab in its pane.
   * @param delta Tabs to move, wrapping around.
   */
  void Step(int delta);

  /** @brief Moves the current tab along its strip, up to its ends.
   * @param delta Places to move, to the right if positive.
   */
  void MoveTab(int delta);

  /** @brief Draws the tabs again, such as after a change of view. */
  void RepaintTabs();

  /** @brief Goes to the pane after the focused one, wrapping around. */
  void NextPane();

  /** @brief Keeps a preview tab.
   * @param document Tab to keep.
   */
  void Pin(Document& document);

  /** @brief Keeps the open notes of a folder that was moved.
   * @param move What was moved.
   * @throws std::runtime_error if a note cannot be read.
   */
  void Follow(const FolderMove& move);

  /** @brief Closes the notes of a folder without saving.
   * @param folder Folder path.
   */
  void DiscardFolder(const std::string& folder);

  /** @brief Updates a tab's title after its note was renamed.
   * @param document Tab to update.
   */
  void Retitle(Document& document);

  /** @brief Reloads unedited notes changed elsewhere and drops deleted ones. */
  void Reload();

  /** @brief Brings notes that were changed by the app itself up to date.
   *
   * Unlike Reload, it can be undone in them.
   */
  void Adopt();

  /** @brief Names the dates of tasks again, as it is another day. */
  void RefreshDates();

  /** @brief Applies preferences and the current theme. */
  void Restyle();

 private:
  // Shows the folders of notes whose names are the same.
  void NameTabs();
  // A pane, or two parts and the divider between them.
  struct Node;
  // Where a drop goes; an index of -1 is after the last tab.
  struct Target {
    TabPane* pane;
    DropZone zone;
    int index;
    wxRect highlight;
  };
  enum class Drag { kNone, kActive, kCancelled };

  // Open, when it is no jump.
  Document* OpenTab(const std::string& id, bool preview);
  static NotePlace Here(Document& document);
  void Watch(Document& document);
  void Switched();
  void Activate(TabPane& pane);
  bool Contains(const Document* document) const;

  TabPane* NewPane();
  std::vector<TabPane*> Panes() const;
  TabPane* PaneOf(const Document& document) const;
  Node* Find(Node& node, const std::function<bool(Node&)>& test) const;
  TabPane* Split(TabPane& pane, DropZone side);
  void Collapse(TabPane& pane);
  void Arrange();
  // The same, but the panes glide there; a new one comes from the split.
  void Glide(const TabPane* added = nullptr, DropZone side = DropZone::kCenter);
  void PutPanes(double progress);
  void Arrange(Node& node, const wxRect& area);
  void DrawDividers(wxDC& dc, const Node& node) const;
  PaneLayout Describe(const Node& node) const;
  void Build(Node& node, const PaneLayout& layout,
             std::vector<std::pair<TabPane*, const PaneLayout*>>& panes);

  std::optional<Target> TargetAt(const wxPoint& point,
                                 const Document* dragged) const;
  void Hover(const wxPoint& point, const Document* dragged);
  std::optional<Target> Drop(const wxPoint& point, const Document* dragged);
  void Place(Document& document, const Target& target);
  void ClearHighlight();
  void DragDivider(wxMouseEvent& event);

  Workspace& workspace_;
  const Settings& settings_;
  Handlers handlers_;
  std::vector<std::string> closed_;
  NoteHistory history_;
  // The tab whose place was told to the history already, while another opens.
  Document* left_ = nullptr;
  // Whether Open found its note already shown, and was for a preview.
  bool stayed_ = false;
  bool glanced_ = false;
  Document* last_ = nullptr;
  std::unique_ptr<Node> root_;
  TabPane* active_ = nullptr;
  // Set while tabs move, when the notebooks report passing selections.
  bool moving_ = false;
  Drag drag_ = Drag::kNone;
  wxTimer escape_;
  wxWindow* highlight_ = nullptr;
  ScrollMotion motion_;
  bool begins_ = false;
  Frames frames_{this};
  // The divider under the pointer.
  Node* divider_ = nullptr;
  // Whether it moved since the button went down.
  bool resized_ = false;
};

}  // namespace mandua::gui
