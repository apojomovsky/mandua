#pragma once

#include <wx/aui/auibook.h>
#include <wx/panel.h>

#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "gui/editor.h"
#include "gui/markdown_view.h"
#include "mandua/edit_session.h"
#include "mandua/settings.h"
#include "mandua/workspace.h"

namespace mandua::gui {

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
   * @param parent Notebook.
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

  /** @brief Gets how the note is shown.
   * @return Current view.
   */
  [[nodiscard]] View Showing() const { return view_; }

  /** @brief Brings the formatted text up to date, if shown. */
  void Render();

  /** @brief Gets the formatted view.
   * @return View, or `nullptr` if it was never shown.
   */
  MarkdownView* Reader() { return reader_; }

  /** @brief Focuses the editor, or the formatted text when reading. */
  void Focus();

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
  EditSession session_;
  const Settings& settings_;
  std::filesystem::path root_;
  Editor* editor_;
  wxWindow* divider_ = nullptr;
  MarkdownView* reader_ = nullptr;
  std::function<void(const std::string&)> follow_;
  std::function<void()> menu_;
  View view_ = View::kSource;
  bool preview_ = false;
  bool loading_ = false;
};

/** @brief The tabbed, splittable area holding the open notes. */
class Documents : public wxAuiNotebook {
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
    std::function<void(const std::string& copy)> conflict;
    /** @brief A note could not be saved. */
    std::function<void(const std::string& reason)> failed;
    /** @brief The user asked to close a tab. */
    std::function<void(Document&)> close;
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
  };

  /** @brief Creates an area with no tabs.
   * @param parent Owning window.
   * @param workspace Notes to edit; must outlive the area.
   * @param settings Preferences; must outlive the area.
   */
  Documents(wxWindow* parent, Workspace& workspace, const Settings& settings);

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
   * @return Tabs in opening order.
   */
  [[nodiscard]] std::vector<Document*> All() const;

  /** @brief Gets the tabs sharing a pane, from left to right.
   * @param document Any tab of the pane.
   * @return Tabs of the pane.
   */
  std::vector<Document*> Pane(Document& document);

  /** @brief Shows a tab and focuses its editor.
   * @param document Tab to show.
   */
  void ShowTab(Document& document);

  /** @brief Writes a note if it has unsaved edits.
   * @param document Tab to save.
   * @return False if writing failed.
   */
  bool Save(Document& document);

  /** @brief Writes every unsaved note.
   * @return False if any write failed.
   */
  bool SaveAll();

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

  /** @brief Moves the current tab to a new pane, if its pane has others.
   * @param direction `wxRIGHT` or `wxBOTTOM`.
   */
  void SplitCurrent(int direction);

  /** @brief Shows a neighbour of the current tab in its pane.
   * @param delta Tabs to move, wrapping around.
   */
  void Step(int delta);

  /** @brief Keeps a preview tab.
   * @param document Tab to keep.
   */
  void Pin(Document& document);

  /** @brief Updates a tab's title after its note was renamed.
   * @param document Tab to update.
   */
  void Retitle(Document& document);

  /** @brief Reloads unedited notes changed elsewhere and drops deleted ones. */
  void Reload();

  /** @brief Applies preferences and the current theme. */
  void Restyle();

 private:
  void Watch(Document& document);
  void RepaintTabs();
  Document* At(int page) const;

  Workspace& workspace_;
  const Settings& settings_;
  Handlers handlers_;
  std::vector<std::string> closed_;
  Document* last_ = nullptr;
};

}  // namespace mandua::gui
