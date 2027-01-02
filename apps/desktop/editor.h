#pragma once

#include <wx/dnd.h>
#include <wx/stc/stc.h>

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/format.h"
#include "mandua/live_view.h"
#include "mandua/settings.h"
#include "mandua/tasks.h"
#include "mandua/vim.h"

#include "desktop/insets.h"
#include "desktop/scroll.h"
#include "desktop/table_view.h"

namespace mandua::gui {

/** @brief Distraction-free Markdown editor with a centred writing column. */
class Editor : public wxStyledTextCtrl {
 public:
  /** @brief Creates an empty editor.
   * @param parent Owning window, which scrolls it.
   * @param settings Appearance and editing preferences.
   */
  Editor(SmoothView* parent, const Settings& settings);

  /** @brief Applies preferences and the current theme.
   * @param settings Appearance and editing preferences.
   */
  void ApplyAppearance(const Settings& settings);

  /** @brief Selects the next occurrence of a text, wrapping around.
   * @param needle Text to find, ignoring case.
   * @param forward Whether to search towards the end.
   * @return False if the note does not contain it.
   */
  bool Find(const wxString& needle, bool forward);

  /** @brief Which of the places holding a text is selected. */
  struct Place {
    /** @brief The selected one, from 1. */
    int at = 0;
    /** @brief How many there are. */
    int all = 0;
  };

  /** @brief Counts the places holding a text.
   * @param needle Text just found.
   * @return Where the selection is among them.
   */
  Place Matches(const wxString& needle);

  /** @brief Marks every place holding a text, also as the note changes.
   * @param needle Text to mark; empty to mark nothing.
   */
  void MarkMatches(const wxString& needle);

  /** @brief Replaces the selected match, and does nothing without one.
   * @param needle Text to find, ignoring case.
   * @param with What to put there, as it is.
   */
  void ReplaceMatch(const wxString& needle, const wxString& with);

  /** @brief Replaces all matches, as one step to undo.
   * @param needle Text to find, ignoring case.
   * @param with What to put there, as it is.
   * @return How many there were.
   */
  int ReplaceMatches(const wxString& needle, const wxString& with);

  /** @brief Takes over the Vim register, search and change of another editor.
   * @param other Editor used before.
   */
  void InheritVim(const Editor& other) { vim_.Inherit(other.vim_); }

  /** @brief Replaces the document and forgets undo history.
   * @param contents Note bytes; kept exactly.
   * @param read_only Whether typing is refused.
   */
  void Load(const std::string& contents, bool read_only);

  /** @brief Puts the cursor somewhere and brings it into view.
   * @param position Byte of the note.
   */
  void GoTo(std::size_t position);

  /** @brief Selects a part and brings it into view.
   *
   * What shows already stays where it is.
   * @param begin First byte of the note.
   * @param end Byte after the last one.
   */
  void Reveal(std::size_t begin, std::size_t end);

  /** @brief Gets the place of the note that the user has in sight.
   * @return Byte of the cursor, or of the first line that shows if the view was
   * scrolled away from it.
   */
  [[nodiscard]] std::size_t InSight();

  /** @brief Brings a place into view, if it does not show.
   * @param position Byte of the note.
   */
  void Uncover(std::size_t position);

  /** @brief Gets where something is.
   * @param position Byte of the note.
   * @return Pixels from the start of the note to its row.
   */
  [[nodiscard]] int PixelOf(std::size_t position);

  /** @brief Gets the document.
   * @return Exact bytes of the edited note.
   */
  [[nodiscard]] std::string Bytes();

  /** @brief Turns modal Vim keys on or off.
   * @param enabled Whether to use them.
   */
  void SetVim(bool enabled);

  /** @brief Gets the Vim mode to show.
   * @return Mode name, empty when Vim keys are off.
   */
  [[nodiscard]] wxString ModeName() const;

  /** @brief Tells whether `Esc` has a meaning for Vim right now.
   * @return True while inserting or selecting.
   */
  [[nodiscard]] bool Modal() const;

  /** @brief Gets what is being typed after `/`, `?` or `:`.
   * @return The whole prompt, or empty when there is none.
   */
  [[nodiscard]] wxString VimPrompt() const;

  /** @brief Gets what the last Vim command had to say.
   * @return Message, usually empty.
   */
  [[nodiscard]] const wxString& VimMessage() const { return message_; }

  /** @brief Sets what `:w` and `:q` do.
   * @param act Receives the request; must not destroy the editor at once.
   */
  void OnVimCommand(std::function<void(const TypedCommand&)> act) {
    act_ = std::move(act);
  }

  /** @brief Sets a callback run whenever the Vim mode changes.
   * @param callback New callback.
   */
  void OnModeChange(std::function<void()> callback);

  /** @brief Sets what links do.
   * @param follow Receives a Ctrl+clicked link.
   * @param names Supplies the targets offered after `[[` is typed.
   */
  void OnLinks(std::function<void(const markdown::Link&)> follow,
               std::function<std::vector<std::string>()> names) {
    follow_ = std::move(follow);
    names_ = std::move(names);
  }

  /** @brief Tells which wiki links lead to no note.
   * @param targets Their targets, as Workspace::MissingLinks gives them.
   */
  void SetMissing(std::set<std::string> targets);

  /** @brief Gets the link around a position.
   * @param position Byte offset.
   * @return The link, or an empty optional.
   */
  [[nodiscard]] std::optional<markdown::Link> LinkAt(int position);

  /** @brief Applies or removes formatting at the selection.
   * @param format What to apply.
   */
  void ApplyFormat(markdown::Format format);

  /** @brief Gets the text style of the line with the cursor.
   * @return Style, as in markdown::TextStyleAt.
   */
  [[nodiscard]] markdown::Format TextStyle();

  /** @brief Gets the formats that are on at the cursor or in the selection.
   * @return Formats, as in markdown::FormatsAt.
   */
  [[nodiscard]] std::vector<markdown::Format> Formats();

  /** @brief Gets the date of the task with the cursor.
   * @return When it is due, if it says so.
   */
  [[nodiscard]] std::optional<Due> DueHere();

  /** @brief Sets the date of the selected lines, which become tasks.
   * @param due The date; empty for none.
   */
  void SetDate(const std::optional<Due>& due);

  /** @brief Sets what a click on the date of a task does.
   * @param ask Called with the cursor in that task.
   */
  void OnDate(std::function<void()> ask) { ask_date_ = std::move(ask); }

  /** @brief Sets what a click on a cell of a table does.
   * @param edit Receives the place of the cell in the note.
   */
  void OnTable(std::function<void(std::size_t)> edit) {
    edit_table_ = std::move(edit);
  }

  /** @brief Goes to a cell of a drawn table, whose lines then show.
   * @param at What TableUnder gave.
   */
  void EnterTable(std::size_t at);

  /** @brief Finds the cell under the pointer.
   * @return Its place in the note, if a table is drawn there.
   */
  [[nodiscard]] std::optional<std::size_t> TableUnder() const;

  /** @brief Gets the text without copying it.
   * @return Text until the next change.
   */
  [[nodiscard]] std::string_view Contents();

  /** @brief Writes a table, as one step to undo.
   * @param edit What TableForm says.
   */
  void ChangeTable(const markdown::TextEdit& edit);

  /** @brief Ticks the task on the line of the cursor, or unticks it.
   * @return False if there is none.
   */
  bool ToggleTask();

  /** @brief Sets what is told when a task that repeats is done.
   * @param tell Called with its next date.
   */
  void OnAgain(std::function<void(const Due&)> tell) {
    again_ = std::move(tell);
  }

  /** @brief Lets the selection be replaced. Scintilla refuses while it has
   * hidden text, such as the marks of a task. */
  void Unprotect();

  /** @brief Turns a date that is being typed as words into a date. */
  void FinishDate();

  /** @brief Names dates again, as it is another day. */
  void RefreshDates();

  /** @brief Takes contents that were written to the file, as an edit.
   * @param contents What the file has.
   */
  void Adopt(const std::string& contents);

  /** @brief Gets the space left of the writing column.
   * @return Distance in pixels.
   */
  [[nodiscard]] int Indent() const;

  /** @brief Sets how files get into the note.
   * @param paste Tries to paste files or a picture; false pastes text instead.
   * @param drop Receives files dropped at the cursor.
   */
  void OnAttach(std::function<bool()> paste,
                std::function<void(const wxArrayString&)> drop) {
    paste_ = std::move(paste);
    drop_ = std::move(drop);
  }

  /** @brief Sets how images of the note are found.
   * @param find Gets the image at an address as written in the note, or an
   *             invalid one.
   */
  void OnImage(std::function<wxImage(const std::string&)> find) {
    find_image_ = std::move(find);
  }

 private:
  class Drop;

  // The label that stands for the words of a date.
  struct Label {
    wxString text;
    int width = 0;
    // Bytes of the words left to make room for it.
    std::size_t room = 0;
    bool late = false;
    bool today = false;
  };

  void ApplyStyles(const Settings& settings);
  void ShowLive();
  void MarkLinks();
  void ShowMatches();
  std::set<std::string> missing_;
  void Change(const markdown::TextEdit& edit);
  // What is typed next is undone apart from what was typed before.
  void EndUndoStep();
  void DrawGlyphs();
  void DrawCode(wxGraphicsContext& gc);
  void SpaceLines(const Settings& settings);
  void DrawStrikes(wxDC& dc);
  const Label& LabelOf(const markdown::DateWords& date);
  void DrawDates(wxGraphicsContext& gc);
  void NoticeDate();
  // The date of a task at a place.
  const markdown::DateWords* DateAt(const wxPoint& point);
  [[nodiscard]] wxFont FontOf(int style);
  // Where letters stand, from the top of a line.
  [[nodiscard]] int Baseline();
  wxBitmap DrawInset(const markdown::Inset& inset, int width,
                     std::string& problem);
  // Opens the diagram at a point.
  bool OpenDiagram(const wxPoint& point);
  // Goes into a picture beside the cursor instead of what a key does; false if
  // there is none.
  bool EnterPicture(int key);
  [[nodiscard]] wxRect GlyphArea(const markdown::Glyph& glyph);
  // The checkbox at a place, if a click would tick it.
  const markdown::Glyph* TaskAt(const wxPoint& point);
  bool TickAt(const wxPoint& point);
  bool Tick(std::size_t position);
  // The note that a link at a place goes to.
  std::optional<markdown::Link> LinkUnder(const wxPoint& point);
  // The cell of a drawn table at a place.
  [[nodiscard]] std::optional<TableSpot> TableAt(const wxPoint& point) const;
  // Widest that pictures can be.
  [[nodiscard]] int InsetWidth() const;
  void ShowPointer(const wxPoint& point, bool control);
  void CentreColumn();
  void OfferNames();
  void CloseLink();
  bool Feed(std::string_view key);
  void HandleKeyDown(wxKeyEvent& event);
  bool HandleItem(const wxKeyEvent& event);
  void HandleChar(wxKeyEvent& event);
  void LeaveModes();
  void Restore(VimResult::History history);
  void ShowMode();

  SmoothView* scroller_;
  Insets insets_;
  int font_size_ = 0;
  wxFont table_font_;
  std::function<wxImage(const std::string&)> find_image_;
  // What is marked wherever it is.
  wxString marked_;
  // Width the column was centred in.
  int centred_ = -1;
  markdown::LiveView live_;
  // Styles in use, kept in step with the text; stale while it changes.
  std::string styles_;
  int baseline_ = 0;
  bool stale_ = true;
  bool live_preview_ = true;
  int line_width_ = 760;
  bool line_numbers_ = false;
  Vim vim_;
  bool vim_enabled_ = false;
  wxString message_;
  // By the words, for the day they were made.
  std::map<std::string, Label> labels_;
  Day labels_day_;
  wxFont label_font_;
  DateTyping typing_;
  std::optional<TypedDue> pending_;
  bool undone_ = false;
  std::function<void()> ask_date_;
  std::function<void(std::size_t)> edit_table_;
  std::function<void(const Due&)> again_;
  std::function<void(const TypedCommand&)> act_;
  bool restoring_ = false;
  int restored_at_ = -1;
  std::function<void()> mode_changed_;
  std::function<void(const markdown::Link&)> follow_;
  std::function<std::vector<std::string>()> names_;
  std::function<bool()> paste_;
  std::function<void(const wxArrayString&)> drop_;
};

}  // namespace mandua::gui
