#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/box.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/diagram.h"
#include "mandua/format.h"
#include "mandua/live_view.h"
#include "mandua/settings.h"
#include "mandua/tasks.h"
#include "mandua/vim.h"

#include "terminal/table_text.h"

namespace mandua {

/** @brief What the terminal editor asks of the application. */
struct EditorHost {
  /** @brief Supplies the targets offered after `[[` is typed. */
  std::function<std::vector<std::string>()> names;
  /** @brief Puts text on the system clipboard. */
  std::function<void(const std::string&)> copy;
  /** @brief The text changed. */
  std::function<void()> changed;
  /** @brief Vim asked for a command of the app. */
  std::function<void(const TypedCommand&)> run;
  /** @brief Draws a diagram with characters, to fit in some columns. */
  std::function<std::shared_ptr<const Drawing>(const std::string&, int)> draw;
};

/** @brief Markdown editor drawn with terminal cells.
 *
 * Holds the exact bytes of a note and shows them formatted, as the desktop
 * editor does.
 */
class Editor : public ftxui::ComponentBase {
 public:
  /** @brief Creates an empty editor.
   * @param settings Editing preferences.
   * @param host Callbacks; all must be set.
   */
  Editor(const Settings& settings, EditorHost host);

  /** @brief Applies preferences.
   * @param settings Editing preferences.
   */
  void Configure(const Settings& settings);

  /** @brief Takes over what was copied, and the registers and searches of Vim.
   * @param other Editor used before.
   */
  void Inherit(const Editor& other) {
    vim_.Inherit(other.vim_);
    clipboard_ = other.clipboard_;
  }

  /** @brief Replaces the document and forgets undo history.
   * @param text Note bytes; kept exactly.
   * @param read_only Whether changes are refused.
   * @param cursor Where to put the cursor, as far as the text goes.
   */
  void Load(std::string text, bool read_only, std::size_t cursor = 0);

  /** @brief Gets the document.
   * @return Exact bytes of the edited note.
   */
  [[nodiscard]] const std::string& Text() const { return text_; }

  /** @brief Gets the cursor.
   * @return Byte offset.
   */
  [[nodiscard]] std::size_t Cursor() const { return cursor_; }

  /** @brief Moves the cursor, dropping the selection.
   * @param cursor Byte offset.
   */
  void SetCursor(std::size_t cursor);

  /** @brief Tells whether the note is being worked on or only shown.
   * @param editing Whether to reveal symbols and follow the cursor.
   */
  void SetEditing(bool editing);

  /** @brief Scrolls without moving the cursor.
   * @param pages Pages down, or up if negative.
   */
  void Scroll(int pages);

  /** @brief Scrolls without moving the cursor, even out of view.
   * @param rows Rows down, or up if negative.
   */
  void ScrollRows(int rows);

  /** @brief Tells whether the note is being worked on.
   * @return What SetEditing was last told.
   */
  [[nodiscard]] bool Editing() const { return editing_; }

  /** @brief Gets the place of the note that the user has in sight.
   * @return Byte offset of the cursor, or of the first line that shows if the
   * view was scrolled away from it.
   */
  [[nodiscard]] std::size_t InSight();

  /** @brief Tells which part of the note is being looked at.
   * @return How far down the note it is, from 0 to 1: the cursor while editing,
   * unless the view was scrolled away, or else the middle of the view.
   */
  [[nodiscard]] float Progress();

  /** @brief Tells whether the note is drawn at a place.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @return Whether the place belongs to the note.
   */
  [[nodiscard]] bool Contains(int x, int y) const { return box_.Contain(x, y); }

  /** @brief Accepts the note name offered at a place, if any.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @return Whether there was one.
   */
  bool PickName(int x, int y);

  /** @brief Ticks or unticks the checkbox at a place, if any.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @return Whether there was one that may be changed.
   */
  bool TickAt(int x, int y);

  /** @brief Ticks or unticks a task without moving the cursor.
   * @param index Which one, counting all in the note.
   * @param count How many the caller believes there are.
   * @return False if that is not so, or the note may not change.
   */
  bool TickTask(std::size_t index, std::size_t count);

  /** @brief Finds what is drawn at a place.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @return Byte offset of the nearest character, or of the link to a note in a
   * drawn table.
   */
  [[nodiscard]] std::size_t PositionAt(int x, int y);

  /** @brief Finds the diagram drawn at a place.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @return Its source, or nothing.
   */
  [[nodiscard]] std::optional<std::string> DiagramAt(int x, int y);

  /** @brief Gets how wide the note is.
   * @return Columns for its text.
   */
  [[nodiscard]] int Room() const { return TextWidth(); }

  /** @brief Starts editing where the pointer was pressed.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @param word Whether to select the word there.
   */
  void Press(int x, int y, bool word);

  /** @brief Selects up to where the pointer was dragged.
   * @param x Column of the screen.
   * @param y Row of the screen.
   */
  void Drag(int x, int y);

  /** @brief Ends what Press() started. */
  void Release();

  /** @brief Inserts text as it is, as one undo step.
   * @param text Text with LF line endings.
   */
  void Paste(std::string_view text);

  /** @brief Applies or removes formatting at the selection.
   * @param format What to apply.
   */
  void Apply(markdown::Format format);

  /** @brief Writes a table, as one step to undo.
   * @param edit What TableForm says.
   */
  void ChangeTable(const markdown::TextEdit& edit);

  /** @brief Tells which cell of a drawn table was clicked.
   * @return Its place in the text; nothing if something was selected instead.
   */
  [[nodiscard]] std::optional<std::size_t> ClickedCell() const {
    return Selected() || read_only_ ? std::nullopt : pressed_.cell;
  }

  /** @brief Ticks or unticks the task on the line of the cursor. */
  void ToggleTask();

  /** @brief Gets the date of the task with the cursor.
   * @return When it is due, if it says so.
   */
  [[nodiscard]] std::optional<Due> DueHere() const;

  /** @brief Sets the date of the selected lines, which become tasks.
   * @param due The date; empty for none.
   */
  void SetDate(const std::optional<Due>& due);

  /** @brief Turns a date that is being typed as words into a date. */
  void FinishDate();

  /** @brief Goes to the task whose date is drawn at a place, if any.
   * @param x Column of the screen.
   * @param y Row of the screen.
   * @return False if there is no date.
   */
  bool PickDate(int x, int y);

  /** @brief Takes contents that were written to the file, as an edit.
   * @param contents What the file has.
   */
  void Adopt(std::string_view contents);

  /** @brief Tells which wiki links lead to no note.
   * @param targets Their targets, as Workspace::MissingLinks gives them.
   */
  void SetMissing(std::set<std::string> targets);

  /** @brief Selects the whole note. */
  void SelectAll();

  /** @brief Selects an occurrence of a text, wrapping around.
   * @param needle Text to find, ignoring case.
   * @param forward Whether to search towards the end.
   * @param stay Whether the current match may be found again.
   * @return False if the note does not contain it.
   */
  bool Find(std::string_view needle, bool forward, bool stay);

  /** @brief Replaces the selected text if it is a match, leaving the cursor
   * past what is written.
   * @param needle Text that was found, ignoring case.
   * @param with What takes its place, as it is.
   */
  void ReplaceMatch(std::string_view needle, std::string_view with);

  /** @brief Replaces every match, as one step to undo.
   * @param needle Text to find, ignoring case.
   * @param with What takes its place, as it is.
   * @return How many there were.
   */
  int ReplaceMatches(std::string_view needle, std::string_view with);

  /** @brief Tells whether plain keys type.
   * @return False in Vim's other modes, and while only moving around.
   */
  [[nodiscard]] bool Typing() const { return Inserting() && !Navigating(); }

  /** @brief Gets the mode to show.
   * @return Mode name.
   */
  [[nodiscard]] std::string ModeName() const;

  /** @brief Gets what is being typed after `/`, `?` or `:`.
   * @return The whole prompt, or empty when there is none.
   */
  [[nodiscard]] const std::string& VimPrompt() const { return vim_.Prompt(); }

  /** @brief Gets what the last key had to say.
   * @return Message, usually empty.
   */
  [[nodiscard]] const std::string& Message() const { return message_; }

  /** @brief Gets where the cursor is, for people.
   * @return Line and column, as in `Ln 3, Col 1`.
   */
  [[nodiscard]] std::string Place() const;

  /** @brief Handles a key.
   * @param event Key pressed.
   * @return False if the key means nothing here.
   */
  bool OnEvent(ftxui::Event event) override;

  /** @brief Lays the note out.
   * @return Element that takes all the room it is given.
   */
  ftxui::Element OnRender() override;

  /** @brief Tells the library that the editor takes keys.
   * @return True.
   */
  [[nodiscard]] bool Focusable() const override { return true; }

 private:
  class View;

  struct Paint {
    ftxui::Color colour = ftxui::Color::Default;
    bool bold = false;
    bool italic = false;
    bool strike = false;
    bool underline = false;
  };

  // One or two columns of the screen, and the source they stand for.
  struct Cell {
    std::string glyph;
    int width = 1;
    std::size_t begin = 0;
    std::size_t end = 0;
    Paint paint;
  };

  // Cells of a row of the screen, from `first` to before `last`.
  struct Row {
    std::size_t first = 0;
    std::size_t last = 0;
    int indent = 0;
  };

  struct FigureRow {
    // One for each column.
    std::vector<std::string> glyphs;
    bool muted = false;
    // The same for tables, and otherwise empty.
    std::vector<Paint> paints = {};
  };

  // Rows of a drawing, or of what there is to say about it.
  struct Figure {
    std::vector<FigureRow> rows;
    // Whether the source is right, so that this can stand for it.
    bool whole = false;
    // Whether it was made for when the source shows.
    bool open = false;
    // Of a table, which begins at a row.
    TableText table = {};
    std::size_t from = 0;
  };

  // A line of the note, wrapped. A diagram takes the rows of its first line,
  // and leaves none to the others, or else goes below its last one.
  struct Line {
    std::size_t begin = 0;
    std::size_t end = 0;
    std::vector<Cell> cells;
    std::vector<Row> rows;
    std::shared_ptr<const Figure> figure;
    const markdown::Inset* inset = nullptr;

    [[nodiscard]] std::size_t Height() const {
      return rows.size() + (figure ? figure->rows.size() : 0);
    }
    // Rows that the cursor can be moved to.
    [[nodiscard]] std::size_t Steps() const {
      return rows.empty() ? Height() : rows.size();
    }
  };

  // What decides which symbols show.
  struct Reveal {
    std::size_t begin = 0;
    std::size_t end = 0;
    std::size_t cursor = 0;
    bool editing = false;
  };

  // A character, or the empty end of a line.
  struct Hit {
    std::size_t begin = 0;
    std::size_t end = 0;
    const markdown::Inset* inset = nullptr;
    // Where the text of a cell begins, in a drawn table.
    std::optional<std::size_t> cell = std::nullopt;
  };

  struct Spot {
    std::size_t line = 0;
    std::size_t row = 0;
    int x = 0;
  };

  enum class Kind { kTyping, kErasing, kOther };

  struct Change {
    std::size_t begin = 0;
    std::string removed;
    std::string inserted;
  };

  struct Step {
    std::vector<Change> changes;
    std::size_t before = 0;
    std::size_t after = 0;
    Kind kind = Kind::kOther;
  };

  // Everything known about a pressed arrow or similar key.
  struct Move {
    char key = 0;
    bool shift = false;
    bool ctrl = false;
  };

  [[nodiscard]] static Move ParseMove(const ftxui::Event& event);
  [[nodiscard]] std::size_t LineOf(std::size_t position) const;
  [[nodiscard]] std::size_t LineEnd(std::size_t line) const;
  [[nodiscard]] std::size_t Next(std::size_t position) const;
  [[nodiscard]] std::size_t Previous(std::size_t position) const;
  [[nodiscard]] std::size_t WordFrom(std::size_t position, bool forward) const;
  [[nodiscard]] bool Selected() const { return select_begin_ != select_end_; }
  [[nodiscard]] bool Inserting() const;
  // Moving around without Vim keys, which a note that may not change allows
  // only.
  [[nodiscard]] bool Navigating() const {
    return !settings_.vim_mode && (navigating_ || read_only_);
  }
  bool HandleNavigation(const ftxui::Event& event);
  [[nodiscard]] int Gutter() const;
  [[nodiscard]] int TextWidth() const;

  void Sync();
  [[nodiscard]] Paint PaintOf(std::size_t position, bool revealed) const;
  [[nodiscard]] Line Lay(std::size_t index, bool folds = true) const;
  // The diagram or table that a line is part of, if any.
  [[nodiscard]] const markdown::Inset* InsetOf(std::size_t line) const;
  [[nodiscard]] bool Opened(const markdown::Inset& inset) const;
  [[nodiscard]] std::shared_ptr<const Figure> FigureOf(
      const markdown::Inset& inset) const;
  [[nodiscard]] std::shared_ptr<const Figure> TableOf(
      const markdown::Inset& inset, bool open) const;
  // The text of the cell that a figure has at a place, or its link to a note.
  [[nodiscard]] static std::optional<std::size_t> CellIn(const Line& line,
                                                         std::size_t row,
                                                         int x);
  [[nodiscard]] std::size_t RowsDownTo(const Spot& spot) const;
  void KeepRow();
  void SettleTop();
  void AddCells(Line& line, bool revealed) const;
  void Wrap(Line& line) const;
  [[nodiscard]] static Spot Locate(const Line& line, std::size_t index,
                                   std::size_t position);
  [[nodiscard]] static Hit HitIn(const Line& line, std::size_t row, int x);
  [[nodiscard]] Hit HitAt(int x, int y) const;
  [[nodiscard]] Reveal Shown() const;
  void Tick(const markdown::Glyph& glyph);
  void Put(const markdown::TextEdit& edit);
  void NoticeDate();
  bool HandleKey(const ftxui::Event& event);
  [[nodiscard]] Spot Back(Spot from, std::size_t rows) const;
  void KeepVisible();
  void Draw(ftxui::Screen& screen, const ftxui::Box& box, bool focused);
  void DrawRow(ftxui::Screen& screen, const Line& line, const Row& row, int x,
               int y) const;
  void DrawFigure(ftxui::Screen& screen, const Line& line, std::size_t row,
                  int x, int y) const;
  void DrawNames(ftxui::Screen& screen, int x, int y);

  void Replace(std::size_t begin, std::size_t end, std::string_view with,
               std::size_t cursor, Kind kind);
  void Splice(std::size_t begin, std::size_t end, std::string_view with);
  void OpenStep();
  void CloseStep();
  void Undo();
  void Redo();
  void Insert(std::string_view text);
  void Erase(bool forward);
  void Indent(bool more);
  void Break();
  void Select(std::size_t cursor, bool extend);
  void Go(const Move& move);
  void GoRows(int rows, bool extend);
  void Copy();
  bool HandleVim(const ftxui::Event& event);
  bool FeedVim(std::string_view key);
  void OfferNames();
  void FilterNames();
  bool HandleNames(const ftxui::Event& event);
  void AcceptName();

  Settings settings_;
  EditorHost host_;
  std::string text_;
  bool read_only_ = false;
  std::size_t cursor_ = 0;
  std::size_t anchor_ = 0;
  std::size_t select_begin_ = 0;
  std::size_t select_end_ = 0;
  bool editing_ = false;
  bool navigating_ = false;
  std::string message_;

  // Worked out from the text when it is next needed.
  bool stale_ = true;
  markdown::LiveView live_;
  std::set<std::string> missing_;
  std::vector<std::size_t> lines_;
  // Of the diagrams of the note, for the width they were made for.
  mutable std::vector<std::shared_ptr<const Figure>> figures_;
  mutable int figures_width_ = 0;
  // The diagram being changed, as it was when it was last right.
  mutable std::shared_ptr<const Drawing> good_;
  mutable std::size_t good_begin_ = 0;

  std::size_t top_line_ = 0;
  std::size_t top_row_ = 0;
  int left_ = 0;
  int width_ = 80;
  int height_ = 24;
  // Where the note and the offered names were last drawn.
  ftxui::Box box_{0, -1, 0, -1};
  ftxui::Box names_box_{0, -1, 0, -1};
  std::size_t names_first_ = 0;
  // Whether the view goes where the cursor does, until the wheel is turned.
  bool follow_ = true;
  // While a button is down, lines keep the look they had before.
  std::optional<Reveal> held_;
  // What it was when the note was last drawn.
  Reveal drawn_;
  Hit pressed_;
  // Column that moving up and down keeps to, while the cursor stays put.
  int column_ = 0;
  std::size_t column_at_ = std::string::npos;

  std::vector<Step> undo_;
  std::vector<Step> redo_;
  bool grouping_ = false;
  bool group_open_ = false;
  bool sealed_ = true;

  DateTyping typing_;
  std::optional<TypedDue> pending_;

  Vim vim_;
  // Terminals do not let the clipboard be read, so this is what was copied.
  std::string clipboard_;

  std::vector<std::string> names_;
  std::vector<std::string> offered_;
  std::size_t offer_ = 0;
  std::size_t names_from_ = 0;
};

}  // namespace mandua
