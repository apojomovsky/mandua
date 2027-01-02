#include "terminal/editor.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <memory>
#include <sstream>
#include <utility>

#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/string.hpp>

#include "mandua/dates.h"
#include "mandua/format.h"
#include "mandua/fuzzy.h"
#include "mandua/language.h"
#include "mandua/text.h"
#include "mandua/wiki_links.h"

#include "terminal/colours.h"
#include "terminal/preview.h"

namespace mandua {
namespace {

using ftxui::Event;
using markdown::Glyph;
using markdown::Inset;
using markdown::Look;

constexpr std::size_t kUndoLimit = 1000;
constexpr std::size_t kNamesShown = 8;
constexpr int kNamesWidth = 40;

bool Continuation(char c) {
  return (static_cast<unsigned char>(c) & 0xc0) == 0x80;
}

// 0 for blanks, 1 for word characters, 2 for punctuation, 3 for line ends.
int Class(char c) {
  const auto byte = static_cast<unsigned char>(c);
  if (c == '\n' || c == '\r') return 3;
  if (std::isspace(byte)) return 0;
  return byte >= 0x80 || std::isalnum(byte) || c == '_' ? 1 : 2;
}

// Size of a list marker with the blanks around it, tasks included.
std::size_t MarkerSize(std::string_view line) {
  std::size_t at = line.find_first_not_of(' ');
  if (at == std::string_view::npos) return 0;
  const std::size_t start = at;
  while (at < line.size() && line[at] >= '0' && line[at] <= '9') ++at;
  const auto rest = line.substr(at);
  const bool numbered =
      at > start && (rest.starts_with(". ") || rest.starts_with(") "));
  const bool bulleted =
      at == start && (rest.starts_with("- ") || rest.starts_with("* ") ||
                      rest.starts_with("+ ") || rest.starts_with("> "));
  if (!numbered && !bulleted) return 0;
  at += 2;
  if (line.size() >= at + 4 && line[at] == '[' && line[at + 2] == ']' &&
      line[at + 3] == ' ') {
    at += 4;
  }
  return at;
}

}  // namespace

// Lays the note out only once its size on screen is known.
class Editor::View : public ftxui::Node {
 public:
  View(Editor& editor, bool focused) : editor_(editor), focused_(focused) {}

  void ComputeRequirement() override {
    requirement_ = {};
    requirement_.flex_grow_x = requirement_.flex_grow_y = 1;
    requirement_.flex_shrink_x = requirement_.flex_shrink_y = 1;
  }

  void Render(ftxui::Screen& screen) override {
    editor_.Draw(screen, box_, focused_);
  }

 private:
  Editor& editor_;
  bool focused_;
};

Editor::Editor(const Settings& settings, EditorHost host)
    : settings_(settings), host_(std::move(host)) {
  vim_.UseClipboard(
      [this] {
        return clipboard_;
      },
      [this](const std::string& text) {
        clipboard_ = text;
        host_.copy(text);
      });
}

void Editor::Configure(const Settings& settings) {
  if (settings.vim_mode != settings_.vim_mode) {
    CloseStep();
    vim_.Reset();
    navigating_ = false;
  }
  settings_ = settings;
  // The language may be another.
  figures_.clear();
}

void Editor::Load(std::string text, bool read_only, std::size_t cursor) {
  text_ = std::move(text);
  read_only_ = read_only;
  stale_ = true;
  held_.reset();
  drawn_ = {};
  good_.reset();
  undo_.clear();
  redo_.clear();
  CloseStep();
  vim_.Reset();
  offered_.clear();
  message_.clear();
  typing_ = {};
  pending_.reset();
  if (cursor == 0) top_line_ = top_row_ = 0;
  cursor = std::min(cursor, text_.size());
  while (cursor > 0 && cursor < text_.size() && Continuation(text_[cursor])) {
    --cursor;
  }
  SetCursor(cursor);
}

void Editor::SetCursor(std::size_t cursor) {
  Select(cursor, false);
}

void Editor::SetEditing(bool editing) {
  if (editing == editing_) return;
  editing_ = editing;
  navigating_ = false;
  offered_.clear();
  message_.clear();
  CloseStep();
  vim_.Reset();
  Select(settings_.vim_mode ? Vim::Rest(text_, cursor_) : cursor_, false);
}

bool Editor::Inserting() const {
  return !settings_.vim_mode || vim_.Mode() == VimMode::kInsert;
}

// Text and lines ------------------------------------------------------------

void Editor::SetMissing(std::set<std::string> targets) {
  if (missing_ == targets) return;
  missing_ = std::move(targets);
  stale_ = true;
  Sync();
}

void Editor::Sync() {
  if (!stale_) return;
  stale_ = false;
  live_ = markdown::ViewLive(text_);
  if (!missing_.empty()) markdown::MarkMissing(live_, text_, missing_);
  figures_.clear();
  lines_.assign(1, 0);
  for (auto at = text_.find('\n'); at != std::string::npos;
       at = text_.find('\n', at + 1)) {
    lines_.push_back(at + 1);
  }
}

std::size_t Editor::LineOf(std::size_t position) const {
  const auto after = std::upper_bound(lines_.begin(), lines_.end(), position);
  return static_cast<std::size_t>(after - lines_.begin()) - 1;
}

std::size_t Editor::LineEnd(std::size_t line) const {
  if (line + 1 >= lines_.size()) return text_.size();
  const auto end = lines_[line + 1] - 1;
  return end > lines_[line] && text_[end - 1] == '\r' ? end - 1 : end;
}

std::size_t Editor::Next(std::size_t position) const {
  if (position >= text_.size()) return text_.size();
  if (std::string_view(text_).substr(position).starts_with("\r\n")) {
    return position + 2;
  }
  ++position;
  while (position < text_.size() && Continuation(text_[position])) ++position;
  return position;
}

std::size_t Editor::Previous(std::size_t position) const {
  if (position == 0) return 0;
  --position;
  if (position > 0 && text_[position] == '\n' && text_[position - 1] == '\r') {
    return position - 1;
  }
  while (position > 0 && Continuation(text_[position])) --position;
  return position;
}

std::size_t Editor::WordFrom(std::size_t position, bool forward) const {
  if (forward) {
    if (position >= text_.size()) return position;
    const int kind = Class(text_[position]);
    if (kind == 3) return Next(position);
    while (position < text_.size() && Class(text_[position]) == kind) {
      ++position;
    }
    while (position < text_.size() && Class(text_[position]) == 0) ++position;
    return position;
  }
  if (position > 0 && Class(text_[position - 1]) == 3) {
    return Previous(position);
  }
  while (position > 0 && Class(text_[position - 1]) == 0) --position;
  if (position == 0) return 0;
  const int kind = Class(text_[position - 1]);
  if (kind == 3) return position;
  while (position > 0 && Class(text_[position - 1]) == kind) --position;
  return position;
}

std::string Editor::Place() const {
  const auto start = cursor_ == 0 ? 0 : text_.rfind('\n', cursor_ - 1) + 1;
  const auto line = std::count(
      text_.begin(), text_.begin() + static_cast<std::ptrdiff_t>(start), '\n');
  const auto column = std::count_if(
      text_.begin() + static_cast<std::ptrdiff_t>(start),
      text_.begin() + static_cast<std::ptrdiff_t>(cursor_), [](char c) {
        return !Continuation(c);
      });
  return Tr("Ln {0}, Col {1}", line + 1, column + 1);
}

// Layout --------------------------------------------------------------------

Editor::Paint Editor::PaintOf(std::size_t position, bool revealed) const {
  const auto& style = live_.bytes[position];
  Paint paint;
  paint.bold = style.bold;
  paint.italic = style.italic;
  paint.strike = style.strike;
  switch (style.look) {
    case Look::kHeading1:
    case Look::kHeading2:
      paint.colour = Colours().accent;
      paint.bold = true;
      break;
    case Look::kHeading3:
      paint.bold = true;
      break;
    case Look::kCode:
    case Look::kCodeBlock:
      paint.colour = Colours().Of(style.ink);
      break;
    case Look::kMuted:
    case Look::kSyntax:
      paint.colour = Colours().muted;
      break;
    case Look::kHidden:
      if (revealed) paint.colour = Colours().muted;
      break;
    default:
      break;
  }
  if (style.link && style.look != Look::kHidden) {
    paint.colour = style.missing ? Colours().muted : Colours().link;
    paint.underline = true;
  }
  return paint;
}

void Editor::AddCells(Line& line, bool revealed) const {
  const std::string_view text = text_;
  const auto& glyphs = live_.glyphs;
  auto glyph = std::partition_point(glyphs.begin(), glyphs.end(),
                                    [&](const Glyph& candidate) {
                                      return candidate.end <= line.begin;
                                    });
  const auto shown = Shown();
  const auto& dates = live_.dates;
  const auto date = std::partition_point(
      dates.begin(), dates.end(), [&](const markdown::DateWords& candidate) {
        return candidate.end <= line.begin;
      });
  // A task has one at most.
  const bool labelled = settings_.live_preview && date != dates.end() &&
                        date->end <= line.end &&
                        !(shown.editing && shown.cursor > date->begin &&
                          shown.cursor < date->end);
  int column = 0;
  for (auto at = line.begin; at < line.end;) {
    while (glyph != glyphs.end() && glyph->end <= at) ++glyph;
    if (labelled && at == date->begin) {
      const Moment now = Now();
      Cell cell{"", 1, at, date->end, {}};
      cell.paint.colour = date->done || date->due.day > now.day
                              ? Colours().muted
                          : date->due.day < now.day ? Colours().overdue
                                                    : Colours().date;
      for (const auto& letter : ftxui::Utf8ToGlyphs(WithRemind(
               WithRepeat(DateLabel(date->due, now, date->done), date->repeat),
               date->due))) {
        cell.glyph = letter;
        line.cells.push_back(cell);
        ++column;
      }
      at = date->end;
      continue;
    }
    const bool drawn =
        settings_.live_preview && glyph != glyphs.end() && at >= glyph->lead &&
        !(shown.editing &&
          (glyph->kind == Glyph::Kind::kRule
               ? revealed
               : shown.cursor > glyph->lead && shown.cursor < glyph->end));
    if (drawn) {
      Cell cell{"•", 1, at, glyph->end, {.colour = Colours().accent}};
      if (glyph->kind == Glyph::Kind::kTask)
        cell.glyph = glyph->done ? "☑" : "☐";
      if (glyph->kind == Glyph::Kind::kQuote) cell.glyph = "▎";
      int count = 1;
      if (glyph->kind == Glyph::Kind::kRule) {
        cell.glyph = "─";
        cell.paint.colour = Colours().muted;
        count = TextWidth();
      }
      line.cells.insert(line.cells.end(), static_cast<std::size_t>(count),
                        cell);
      column += count;
      at = glyph->end;
      continue;
    }
    auto next = at + 1;
    while (next < line.end && Continuation(text_[next])) ++next;
    if (settings_.live_preview && !revealed &&
        live_.bytes[at].look == Look::kHidden) {
      at = next;
      continue;
    }
    const auto byte = static_cast<unsigned char>(text_[at]);
    Cell cell{std::string(text.substr(at, next - at)), 1, at, next,
              PaintOf(at, revealed)};
    if (pending_ && at >= pending_->begin && at < pending_->end) {
      cell.paint.colour = Colours().accent;
      cell.paint.underline = true;
    }
    if (byte == '\t') {
      const int stop = settings_.tab_width - column % settings_.tab_width;
      cell.glyph = " ";
      line.cells.insert(line.cells.end(), static_cast<std::size_t>(stop), cell);
      column += stop;
      at = next;
      continue;
    }
    // The terminal would act on control characters, so they never reach it.
    const bool control = byte < 0x20 || byte == 0x7f ||
                         (byte == 0xc2 && next - at == 2 &&
                          static_cast<unsigned char>(text_[at + 1]) < 0xa0);
    if (control || !IsValidUtf8(cell.glyph)) {
      cell.glyph = "·";
      cell.paint.colour = Colours().muted;
    } else if (byte >= 0x80) {
      cell.width = ftxui::string_width(cell.glyph);
    }
    if (cell.width <= 0) {
      // A combining mark belongs to the character before it.
      if (!line.cells.empty() && line.cells.back().end == at) {
        line.cells.back().glyph += cell.glyph;
        line.cells.back().end = next;
      }
    } else {
      column += cell.width;
      line.cells.push_back(std::move(cell));
    }
    at = next;
  }
}

void Editor::Wrap(Line& line) const {
  if (!settings_.word_wrap) {
    line.rows = {{0, line.cells.size(), 0}};
    return;
  }
  const int limit = TextWidth();
  const auto text =
      std::string_view(text_).substr(line.begin, line.end - line.begin);
  const auto body = line.begin + MarkerSize(text);
  int hang = 0;
  for (const auto& cell : line.cells) {
    if (cell.begin >= body) break;
    hang += cell.width;
  }
  if (hang > limit / 2) hang = 0;
  Row row;
  int x = 0;
  std::size_t after_blank = 0;
  for (std::size_t i = 0; i < line.cells.size(); ++i) {
    const auto& cell = line.cells[i];
    const bool blank = cell.glyph == " ";
    // Blanks may run past the edge, where they are not drawn.
    while (!blank && x + cell.width > limit && i > row.first) {
      row.last = after_blank > row.first ? after_blank : i;
      line.rows.push_back(row);
      row = {row.last, 0, hang};
      x = hang;
      for (auto k = row.first; k < i; ++k) x += line.cells[k].width;
    }
    x += cell.width;
    if (blank) after_blank = i + 1;
  }
  row.last = line.cells.size();
  line.rows.push_back(row);
}

Editor::Reveal Editor::Shown() const {
  if (held_) return *held_;
  if (Selected()) return {select_begin_, select_end_, cursor_, editing_};
  return {cursor_, cursor_, cursor_, editing_};
}

const Inset* Editor::InsetOf(std::size_t line) const {
  if (!settings_.live_preview) return nullptr;
  const auto inset = std::partition_point(
      live_.insets.begin(), live_.insets.end(), [&](const Inset& candidate) {
        return candidate.end < lines_[line];
      });
  const bool found = inset != live_.insets.end() &&
                     inset->kind != Inset::Kind::kImage &&
                     inset->begin <= lines_[line];
  return found ? &*inset : nullptr;
}

bool Editor::Opened(const Inset& inset) const {
  const auto shown = Shown();
  return shown.editing && shown.begin <= inset.end && shown.end >= inset.begin;
}

std::shared_ptr<const Editor::Figure> Editor::FigureOf(
    const Inset& inset) const {
  const int width = TextWidth();
  if (figures_.size() != live_.insets.size() || figures_width_ != width) {
    figures_.assign(live_.insets.size(), nullptr);
    figures_width_ = width;
  }
  auto& kept = figures_[static_cast<std::size_t>(&inset - live_.insets.data())];
  const bool open = Opened(inset);
  if (kept && kept->open == open) return kept;
  if (inset.kind == Inset::Kind::kTable) return kept = TableOf(inset, open);
  auto drawing = host_.draw(inset.source, width);
  const std::string problem = drawing->problem;
  auto figure = std::make_shared<Figure>();
  figure->open = open;
  figure->whole = problem.empty();
  if (open && figure->whole) {
    good_ = drawing;
    good_begin_ = inset.begin;
  } else if (open && good_ && good_begin_ == inset.begin) {
    drawing = good_;
  }
  if (drawing->problem.empty()) {
    if (drawing->columns > width) {
      figure->rows.push_back(
          {ftxui::Utf8ToGlyphs(Tr("Wider than this window: z shows it whole")),
           true});
    }
    std::istringstream lines(drawing->content);
    for (std::string line; std::getline(lines, line);) {
      figure->rows.push_back(
          {ftxui::Utf8ToGlyphs(PrintableLine(line)), !figure->whole});
    }
  }
  if (!figure->whole) {
    figure->rows.push_back({ftxui::Utf8ToGlyphs(PrintableLine(problem)), true});
  }
  kept = std::move(figure);
  return kept;
}

std::shared_ptr<const Editor::Figure> Editor::TableOf(const Inset& inset,
                                                      bool open) const {
  auto figure = std::make_shared<Figure>();
  figure->open = open;
  figure->whole = true;
  figure->table = DrawTable(*inset.table, TextWidth());
  if (figure->table.columns > TextWidth()) {
    figure->rows.push_back(
        {ftxui::Utf8ToGlyphs(Tr("Wider than this window: z shows it whole")),
         true});
  }
  figure->from = figure->rows.size();
  for (const auto& line : figure->table.lines) {
    auto& row = figure->rows.emplace_back();
    for (const auto& run : line.runs) {
      Paint paint;
      if (run.look == nullptr) {
        paint.colour = Colours().muted;
      } else {
        const auto& look = *run.look;
        paint.colour = look.code ? Colours().code : Colours().text;
        paint.bold = look.bold || run.header;
        paint.italic = look.italic;
        paint.strike = look.strike;
        if (!look.link.empty()) {
          paint.colour = look.missing ? Colours().muted : Colours().link;
          paint.underline = true;
        }
      }
      for (auto& glyph : ftxui::Utf8ToGlyphs(run.text)) {
        row.glyphs.push_back(std::move(glyph));
        row.paints.push_back(paint);
      }
    }
  }
  return figure;
}

std::optional<std::size_t> Editor::CellIn(const Line& line, std::size_t row,
                                          int x) {
  const auto& figure = *line.figure;
  const auto* inset = line.inset;
  if (inset->kind != Inset::Kind::kTable || row < figure.from) {
    return std::nullopt;
  }
  const std::size_t at = row - figure.from;
  const auto* cell = CellAt(*inset->table, figure.table, at, x);
  if (cell == nullptr || !cell->begin) return std::nullopt;
  int column = 0;
  for (const auto& run : figure.table.lines[at].runs) {
    column += ftxui::string_width(run.text);
    if (column <= x) continue;
    if (run.look == nullptr || !run.look->wiki) break;
    for (const auto& link : FindWikiLinks(inset->source)) {
      if (link.begin >= *cell->begin && link.target == run.look->link) {
        return inset->begin + link.begin;
      }
    }
    break;
  }
  return inset->begin + *cell->begin;
}

Editor::Line Editor::Lay(std::size_t index, bool folds) const {
  Line line;
  line.begin = lines_[index];
  line.end = LineEnd(index);
  if (const auto* inset = InsetOf(index)) {
    auto figure = FigureOf(*inset);
    line.inset = inset;
    if (folds && figure->whole && !figure->open) {
      if (line.begin == inset->begin) line.figure = std::move(figure);
      return line;
    }
    if (line.end >= inset->end) line.figure = std::move(figure);
  }
  const auto shown = Shown();
  const bool revealed =
      !settings_.live_preview ||
      (shown.editing && shown.begin <= line.end && shown.end >= line.begin);
  AddCells(line, revealed);
  Wrap(line);
  return line;
}

Editor::Spot Editor::Locate(const Line& line, std::size_t index,
                            std::size_t position) {
  if (line.rows.empty()) return {index, 0, 0};
  Spot spot{index, line.rows.size() - 1, 0};
  std::size_t cell = line.cells.size();
  for (std::size_t i = 0; i < line.cells.size(); ++i) {
    if (line.cells[i].end > position) {
      cell = i;
      break;
    }
  }
  for (std::size_t row = 0; row < line.rows.size(); ++row) {
    if (cell < line.rows[row].last) {
      spot.row = row;
      break;
    }
  }
  const auto& row = line.rows[spot.row];
  spot.x = row.indent;
  for (auto i = row.first; i < cell; ++i) spot.x += line.cells[i].width;
  return spot;
}

Editor::Hit Editor::HitIn(const Line& line, std::size_t index, int x) {
  if (index >= line.rows.size()) {
    // A drawing is all of its lines.
    return {line.inset->begin, line.inset->end, line.inset,
            CellIn(line, index - line.rows.size(), x)};
  }
  const auto& row = line.rows[index];
  int at = row.indent;
  for (auto i = row.first; i < row.last; ++i) {
    at += line.cells[i].width;
    if (at > x) return {line.cells[i].begin, line.cells[i].end};
  }
  // The end of a wrapped row is where the next one starts.
  const bool wrapped = index + 1 < line.rows.size();
  if (!wrapped || row.last == row.first) return {line.end, line.end};
  const auto& cell = line.cells[row.last - 1];
  return {cell.begin, cell.end};
}

int Editor::Gutter() const {
  if (!settings_.line_numbers) return 0;
  return static_cast<int>(std::to_string(lines_.size()).size()) + 1;
}

// The last column is left for a cursor after the text.
int Editor::TextWidth() const {
  return std::max(width_ - Gutter() - 1, 4);
}

Editor::Spot Editor::Back(Spot from, std::size_t rows) const {
  while (rows > 0) {
    if (from.row >= rows) {
      from.row -= rows;
      return from;
    }
    rows -= from.row;
    if (from.line == 0) return {0, 0, 0};
    --from.line;
    from.row = Lay(from.line).Height();
  }
  return from;
}

std::size_t Editor::RowsDownTo(const Spot& spot) const {
  std::size_t rows = spot.row;
  for (auto line = top_line_; line < spot.line; ++line) {
    rows += Lay(line).Height();
  }
  return rows - top_row_;
}

// The view may start at a line that a drawing now stands for.
void Editor::SettleTop() {
  top_line_ = std::min(top_line_, lines_.size() - 1);
  const auto* inset = InsetOf(top_line_);
  if (inset != nullptr && Lay(top_line_).Height() == 0) {
    top_line_ = LineOf(inset->begin);
    top_row_ = 0;
  }
  top_row_ = std::min(top_row_, Lay(top_line_).Height() - 1);
}

// When a drawing takes the place of lines, or the other way round, the row with
// the cursor stays where it is.
void Editor::KeepRow() {
  const bool changed = std::any_of(live_.insets.begin(), live_.insets.end(),
                                   [&](const Inset& inset) {
                                     if (inset.kind == Inset::Kind::kImage)
                                       return false;
                                     const bool open = Opened(inset);
                                     held_ = drawn_;
                                     const bool before = Opened(inset);
                                     held_.reset();
                                     return open != before;
                                   });
  if (!changed || !settings_.live_preview) return;
  const auto height = static_cast<std::size_t>(std::max(height_, 1));
  const auto index = LineOf(cursor_);
  // What is far away is looked for from the start.
  if (index < top_line_ || index - top_line_ > 2 * height) return;
  held_ = drawn_;
  const auto old = Locate(Lay(index), index, cursor_);
  const auto from = std::pair(top_line_, top_row_);
  const bool above = std::pair(old.line, old.row) < from;
  const auto rows = above ? 0 : RowsDownTo(old);
  held_.reset();
  if (above || rows >= height) return;
  const auto top = Back(Locate(Lay(index), index, cursor_), rows);
  top_line_ = top.line;
  top_row_ = top.row;
}

void Editor::KeepVisible() {
  const auto index = LineOf(cursor_);
  const auto spot = Locate(Lay(index), index, cursor_);
  const auto height = static_cast<std::size_t>(std::max(height_, 1));
  if (!settings_.word_wrap) {
    left_ = std::clamp(left_, std::max(0, spot.x - TextWidth()), spot.x);
  } else {
    left_ = 0;
  }
  const bool above =
      index < top_line_ || (index == top_line_ && spot.row < top_row_);
  if (above) {
    // Far jumps land in the middle, small ones scroll by what is needed.
    const bool far = top_line_ - index > height;
    const auto top = Back(spot, far ? height / 2 : 0);
    top_line_ = top.line;
    top_row_ = top.row;
    return;
  }
  const bool far = index - top_line_ > 2 * height;
  const auto distance = far ? height : RowsDownTo(spot);
  if (distance < height) return;
  const auto top = Back(spot, far ? height / 2 : height - 1);
  top_line_ = top.line;
  top_row_ = top.row;
}

void Editor::Scroll(int pages) {
  ScrollRows(pages * std::max(height_ - 1, 1));
}

std::size_t Editor::InSight() {
  if (follow_) return cursor_;
  Sync();
  const std::size_t its = LineOf(cursor_);
  auto left = static_cast<std::size_t>(std::max(height_, 1)) + top_row_;
  for (auto line = top_line_; line < lines_.size(); ++line) {
    if (line == its) return cursor_;
    const auto rows = Lay(line).Height();
    if (left <= rows) break;
    left -= rows;
  }
  return lines_[top_line_];
}

float Editor::Progress() {
  Sync();
  std::size_t line = top_line_;
  if (editing_ && follow_) {
    line = LineOf(cursor_);
  } else if (top_line_ > 0 || top_row_ > 0) {
    // At the top, the start of the note is meant.
    auto left = static_cast<std::size_t>(height_ / 2) + top_row_;
    while (line + 1 < lines_.size()) {
      const auto rows = Lay(line).Height();
      if (left < rows) break;
      left -= rows;
      ++line;
    }
  }
  if (lines_.size() < 2) return 0;
  return static_cast<float>(line) / static_cast<float>(lines_.size() - 1);
}

void Editor::ScrollRows(int rows) {
  Sync();
  SettleTop();
  follow_ = false;
  if (rows < 0) {
    const auto top =
        Back({top_line_, top_row_, 0}, static_cast<std::size_t>(-rows));
    top_line_ = top.line;
    top_row_ = top.row;
    return;
  }
  auto left = static_cast<std::size_t>(rows);
  while (left > 0) {
    const auto below = Lay(top_line_).Height() - top_row_;
    if (left < below) {
      top_row_ += left;
      break;
    }
    left -= below;
    if (top_line_ + 1 >= lines_.size()) break;
    ++top_line_;
    top_row_ = 0;
  }
  // The end of the note stays at the bottom.
  const auto last = lines_.size() - 1;
  const auto limit = Back({last, Lay(last).Height(), 0},
                          static_cast<std::size_t>(std::max(height_, 1)));
  if (std::pair(top_line_, top_row_) > std::pair(limit.line, limit.row)) {
    top_line_ = limit.line;
    top_row_ = limit.row;
  }
}

// Drawing -------------------------------------------------------------------

ftxui::Element Editor::OnRender() {
  return std::make_shared<View>(*this, Focused());
}

void Editor::DrawRow(ftxui::Screen& screen, const Line& line, const Row& row,
                     int x, int y) const {
  const int right = x + TextWidth();
  int at = x + row.indent - left_;
  for (auto i = row.first; i < row.last; ++i) {
    const auto& cell = line.cells[i];
    const int column = at;
    at += cell.width;
    if (column < x || at > right + 1) continue;
    auto& pixel = screen.PixelAt(column, y);
    pixel.character = cell.glyph;
    pixel.foreground_color = cell.paint.colour == ftxui::Color::Default
                                 ? Colours().text
                                 : cell.paint.colour;
    pixel.bold = cell.paint.bold;
    pixel.italic = cell.paint.italic;
    pixel.strikethrough = cell.paint.strike;
    pixel.underlined = cell.paint.underline;
    pixel.inverted = cell.begin < select_end_ && cell.end > select_begin_;
    // A wide character takes its second column too.
    if (cell.width == 2) screen.PixelAt(column + 1, y).character = "";
  }
  const bool ends = row.last == line.cells.size();
  if (ends && editing_ && select_begin_ <= line.end && line.end < select_end_ &&
      at >= x && at <= right) {
    screen.PixelAt(at, y).inverted = true;
  }
}

void Editor::DrawFigure(ftxui::Screen& screen, const Line& line,
                        std::size_t row, int x, int y) const {
  const auto& [glyphs, muted, paints] = line.figure->rows[row];
  const auto& inset = *line.inset;
  const bool selected = select_begin_ < select_end_ && line.rows.empty() &&
                        select_begin_ <= inset.begin &&
                        select_end_ >= inset.end;
  const auto width = static_cast<std::size_t>(TextWidth());
  for (std::size_t i = 0; i < std::min(glyphs.size(), width); ++i) {
    auto& pixel = screen.PixelAt(x + static_cast<int>(i), y);
    pixel.character = glyphs[i];
    pixel.foreground_color = muted                      ? Colours().muted
                             : IsDiagramLine(glyphs[i]) ? Colours().accent
                                                        : Colours().text;
    if (!paints.empty()) {
      const Paint& paint = paints[i];
      pixel.foreground_color = paint.colour;
      pixel.bold = paint.bold;
      pixel.italic = paint.italic;
      pixel.strikethrough = paint.strike;
      pixel.underlined = paint.underline;
    }
    pixel.inverted = selected;
  }
}

void Editor::Draw(ftxui::Screen& screen, const ftxui::Box& box, bool focused) {
  Sync();
  box_ = box;
  width_ = box.x_max - box.x_min + 1;
  height_ = box.y_max - box.y_min + 1;
  if (width_ < 1 || height_ < 1) return;
  top_line_ = std::min(top_line_, lines_.size() - 1);
  if (editing_ && follow_ && !held_) {
    KeepRow();
    KeepVisible();
  }
  SettleTop();
  drawn_ = Shown();
  if (!editing_) left_ = 0;
  const int gutter = Gutter();
  const int x = box.x_min + gutter;
  auto index = top_line_;
  auto line = Lay(index);
  auto row = top_row_;
  ftxui::Screen::Cursor cursor;
  bool shown = false;
  const auto cursor_line = LineOf(cursor_);
  for (int y = box.y_min; y <= box.y_max; ++y) {
    while (row >= line.Height() && ++index < lines_.size()) {
      line = Lay(index);
      row = 0;
    }
    if (index >= lines_.size()) break;
    if (gutter > 0 && row == 0) {
      const auto number = std::to_string(index + 1);
      int column = x - 1 - static_cast<int>(number.size());
      for (const char digit : number) {
        auto& pixel = screen.PixelAt(column++, y);
        pixel.character = digit;
        pixel.foreground_color = Colours().muted;
      }
    }
    if (row < line.rows.size()) {
      DrawRow(screen, line, line.rows[row], x, y);
    } else {
      DrawFigure(screen, line, row - line.rows.size(), x, y);
    }
    if (index == cursor_line) {
      const auto spot = Locate(line, index, cursor_);
      if (spot.row == row) {
        cursor.x = std::min(x + spot.x - left_, x + TextWidth());
        cursor.y = y;
        shown = true;
      }
    }
    ++row;
  }
  if (!focused || !shown) return;
  cursor.shape = Typing() ? ftxui::Screen::Cursor::BarBlinking
                          : ftxui::Screen::Cursor::BlockBlinking;
  screen.SetCursor(cursor);
  if (!offered_.empty()) DrawNames(screen, cursor.x, cursor.y);
}

void Editor::DrawNames(ftxui::Screen& screen, int x, int y) {
  const auto first = offer_ < kNamesShown ? 0 : offer_ - kNamesShown + 1;
  const auto count = std::min(offered_.size(), kNamesShown);
  // Above the line when there is no room below it.
  const auto rows = static_cast<int>(count);
  const int top = y + rows < screen.dimy() - 4 ? y + 1 : y - rows;
  const int left = std::max(0, std::min(x, screen.dimx() - kNamesWidth - 1));
  names_first_ = first;
  names_box_ = {left, left + kNamesWidth - 1, top, top + rows - 1};
  for (int i = 0; i < rows; ++i) {
    const auto entry = first + static_cast<std::size_t>(i);
    const auto glyphs = ftxui::Utf8ToGlyphs(" " + offered_[entry]);
    for (int column = 0; column < kNamesWidth; ++column) {
      auto& pixel = screen.PixelAt(left + column, top + i);
      pixel = {};
      const auto at = static_cast<std::size_t>(column);
      const bool control = at < glyphs.size() && glyphs[at].size() == 1 &&
                           static_cast<unsigned char>(glyphs[at][0]) < 0x20;
      pixel.character = at < glyphs.size() && !control ? glyphs[at] : " ";
      pixel.background_color =
          entry == offer_ ? Colours().accent : Colours().raised;
      pixel.foreground_color =
          entry == offer_ ? Colours().raised : Colours().bright;
      if (UsedPalette() != Palette::kTheme) {
        // They need a ground to stand out from the note below.
        pixel.background_color = pixel.foreground_color = ftxui::Color::Default;
        pixel.inverted = entry != offer_;
        pixel.bold = entry == offer_;
      }
    }
  }
}

// Changes -------------------------------------------------------------------

void Editor::Splice(std::size_t begin, std::size_t end, std::string_view with) {
  text_.replace(begin, end - begin, with);
  typing_.Follow(begin, end - begin, with.size());
  stale_ = true;
  // What was pressed may have moved.
  held_.reset();
}

void Editor::Replace(std::size_t begin, std::size_t end, std::string_view with,
                     std::size_t cursor, Kind kind) {
  const auto kept = std::string_view(text_).substr(begin, end - begin);
  if (kept == with) return Select(cursor, false);
  bool joins = grouping_ && group_open_;
  if (!grouping_ && !sealed_ && !undo_.empty() && kind != Kind::kOther) {
    const auto& last = undo_.back();
    joins = last.kind == kind && last.after == cursor_;
    if (joins && kind == Kind::kTyping) {
      // A word starting after a blank is a step of its own.
      const auto& typed = last.changes.back().inserted;
      const bool blank = !typed.empty() && Class(typed.back()) == 0;
      joins = !with.empty() && !(blank && Class(with.front()) != 0);
    }
  }
  if (!joins) {
    undo_.push_back({{}, cursor_, 0, kind});
    if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
  }
  group_open_ = grouping_;
  sealed_ = false;
  redo_.clear();
  auto& step = undo_.back();
  auto* last = step.changes.empty() ? nullptr : &step.changes.back();
  if (last != nullptr && kept.empty() &&
      begin == last->begin + last->inserted.size()) {
    last->inserted += with;
  } else {
    step.changes.push_back({begin, std::string(kept), std::string(with)});
  }
  step.after = cursor;
  Splice(begin, end, with);
  Select(cursor, false);
  host_.changed();
}

void Editor::OpenStep() {
  grouping_ = true;
  group_open_ = false;
}

void Editor::CloseStep() {
  grouping_ = group_open_ = false;
  sealed_ = true;
}

void Editor::Undo() {
  if (undo_.empty() || read_only_) return;
  auto step = std::move(undo_.back());
  undo_.pop_back();
  auto first = text_.size();
  for (auto change = step.changes.rbegin(); change != step.changes.rend();
       ++change) {
    Splice(change->begin, change->begin + change->inserted.size(),
           change->removed);
    first = std::min(first, change->begin);
  }
  // Vim leaves the cursor where the change starts.
  Select(settings_.vim_mode && !Inserting() ? Vim::Rest(text_, first)
                                            : step.before,
         false);
  typing_.Undo(text_);
  redo_.push_back(std::move(step));
  sealed_ = true;
  group_open_ = false;
  host_.changed();
}

void Editor::Redo() {
  if (redo_.empty() || read_only_) return;
  auto step = std::move(redo_.back());
  redo_.pop_back();
  auto first = text_.size();
  for (const auto& change : step.changes) {
    Splice(change.begin, change.begin + change.removed.size(), change.inserted);
    first = std::min(first, change.begin);
  }
  Select(
      settings_.vim_mode && !Inserting() ? Vim::Rest(text_, first) : step.after,
      false);
  undo_.push_back(std::move(step));
  sealed_ = true;
  group_open_ = false;
  host_.changed();
}

void Editor::Insert(std::string_view text) {
  const auto begin = Selected() ? select_begin_ : cursor_;
  const auto end = Selected() ? select_end_ : cursor_;
  Replace(begin, end, text, begin + text.size(),
          begin == end ? Kind::kTyping : Kind::kOther);
}

void Editor::Erase(bool forward) {
  if (Selected()) return Insert("");
  if (const auto edit =
          forward ? std::nullopt : markdown::EraseMark(text_, cursor_)) {
    return Replace(edit->begin, edit->end, edit->text, edit->selection_end,
                   Kind::kOther);
  }
  const auto begin = forward ? cursor_ : Previous(cursor_);
  const auto end = forward ? Next(cursor_) : cursor_;
  // Text would join the first or last line of a drawing, unseen.
  Sync();
  const auto beside = forward ? end : begin;
  const auto line = LineOf(cursor_);
  if (begin < end && LineOf(beside) != line && LineEnd(line) > lines_[line]) {
    const auto* inset = InsetOf(LineOf(beside));
    if (inset != nullptr && Lay(LineOf(beside)).rows.empty()) {
      return Select(beside, false);
    }
  }
  if (begin < end) Replace(begin, end, "", begin, Kind::kErasing);
}

void Editor::Break() {
  if (!Selected()) {
    if (const auto edit = markdown::ContinueLine(text_, cursor_)) {
      return Replace(edit->begin, edit->end, edit->text, edit->selection_end,
                     Kind::kOther);
    }
  }
  const auto begin = Selected() ? select_begin_ : cursor_;
  const auto end = Selected() ? select_end_ : cursor_;
  const std::string_view eol =
      text_.find("\r\n") == std::string::npos ? "\n" : "\r\n";
  Replace(begin, end, eol, begin + eol.size(), Kind::kOther);
}

void Editor::Paste(std::string_view text) {
  offered_.clear();
  if (read_only_) {
    message_ = Tr("Read-only: not a text note");
    return;
  }
  std::string converted;
  const bool crlf = text_.find("\r\n") != std::string::npos;
  for (const char c : text) {
    if (c == '\n' && crlf) converted += '\r';
    if (c != '\r') converted += c;
  }
  const auto begin = Selected() ? select_begin_ : cursor_;
  const auto end = Selected() ? select_end_ : cursor_;
  if (settings_.vim_mode && !Inserting()) vim_.Reset();
  Replace(begin, end, converted, begin + converted.size(), Kind::kOther);
  if (!Inserting()) Select(Vim::Rest(text_, cursor_), false);
}

void Editor::Indent(bool more) {
  Sync();
  const auto from = Selected() ? select_begin_ : cursor_;
  const auto to = Selected() ? select_end_ : cursor_;
  if (markdown::HasItems(text_, from, to)) {
    const auto format =
        more ? markdown::Format::kIndent : markdown::Format::kOutdent;
    if (markdown::ApplyFormat(format, text_, from, to)) Apply(format);
    return;
  }
  const auto unit = static_cast<std::size_t>(settings_.tab_width);
  const auto first = LineOf(Selected() ? select_begin_ : cursor_);
  // A selection ending where a line starts does not include that line.
  auto last = LineOf(Selected() ? select_end_ : cursor_);
  if (Selected() && last > first && select_end_ == lines_[last]) --last;
  if (more && first == last) {
    const auto line = lines_[first];
    std::size_t column = 0;
    const auto at = Selected() ? select_begin_ : cursor_;
    for (auto i = line; i < at; ++i) column += Continuation(text_[i]) ? 0 : 1;
    return Insert(std::string(unit - column % unit, ' '));
  }
  std::string block;
  for (auto line = first; line <= last; ++line) {
    const auto end = line + 1 < lines_.size() ? lines_[line + 1] : text_.size();
    auto content =
        std::string_view(text_).substr(lines_[line], end - lines_[line]);
    if (more) {
      if (LineEnd(line) > lines_[line]) block.append(unit, ' ');
    } else if (content.starts_with('\t')) {
      content.remove_prefix(1);
    } else {
      for (std::size_t i = 0; i < unit && content.starts_with(' '); ++i) {
        content.remove_prefix(1);
      }
    }
    block += content;
  }
  const bool selected = Selected();
  const auto begin = lines_[first];
  const auto end = last + 1 < lines_.size() ? lines_[last + 1] : text_.size();
  const auto after = begin + block.size();
  // Only unindenting gets here without a selection.
  const auto place =
      selected ? after : cursor_ - std::min(end - after, cursor_ - begin);
  Replace(begin, end, block, place, Kind::kOther);
  if (selected) {
    anchor_ = select_begin_ = begin;
    select_end_ = after;
  }
}

void Editor::Apply(markdown::Format format) {
  if (read_only_) return;
  const auto begin = Selected() ? select_begin_ : cursor_;
  const auto end = Selected() ? select_end_ : cursor_;
  const auto edit = markdown::ApplyFormat(format, text_, begin, end);
  const bool typing = Inserting();
  if (!typing) vim_.Reset();
  if (!edit) return Select(cursor_, false);
  Replace(edit->begin, edit->end, edit->text, edit->selection_end,
          Kind::kOther);
  if (!typing) return Select(Vim::Rest(text_, edit->selection_begin), false);
  anchor_ = select_begin_ = edit->selection_begin;
  select_end_ = edit->selection_end;
}

void Editor::ChangeTable(const markdown::TextEdit& edit) {
  if (read_only_) return;
  typing_.Forget();
  pending_.reset();
  const bool typing = Inserting();
  if (!typing) vim_.Reset();
  Replace(edit.begin, edit.end, edit.text, edit.selection_end, Kind::kOther);
  if (!typing) Select(Vim::Rest(text_, edit.selection_begin), false);
}

std::optional<Due> Editor::DueHere() const {
  return DueAt(text_, cursor_);
}

void Editor::SetDate(const std::optional<Due>& due) {
  if (read_only_) return;
  typing_.Forget();
  pending_.reset();
  const bool selected = Selected();
  const auto edit = SetDue(text_, selected ? select_begin_ : cursor_,
                           selected ? select_end_ : cursor_, due);
  const bool typing = Inserting();
  if (selected && !typing) vim_.Reset();
  if (!edit) return Select(cursor_, false);
  Replace(edit->begin, edit->end, edit->text, edit->selection_end,
          Kind::kOther);
  if (!typing) Select(Vim::Rest(text_, edit->selection_begin), false);
}

// Makes a change that is not where the user is, as a step of its own.
void Editor::Put(const markdown::TextEdit& edit) {
  const bool grouping = grouping_;
  const bool follow = follow_;
  CloseStep();
  std::size_t cursor = cursor_;
  if (cursor >= edit.end) {
    cursor = cursor - edit.end + edit.begin + edit.text.size();
  } else {
    cursor = std::min(cursor, edit.begin + edit.text.size());
  }
  Replace(edit.begin, edit.end, edit.text, cursor, Kind::kOther);
  follow_ = follow;
  grouping ? OpenStep() : CloseStep();
}

void Editor::NoticeDate() {
  Sync();
  pending_ = read_only_ ? std::nullopt : typing_.Pending(text_, live_, Now());
  if (!pending_) return;
  if (LineOf(cursor_) != LineOf(pending_->begin)) return FinishDate();
  if (message_.empty()) message_ = "→ " + TypedLabel(*pending_, Now());
}

void Editor::FinishDate() {
  Sync();
  pending_.reset();
  if (read_only_) return;
  const auto typed = typing_.Pending(text_, live_, Now());
  if (typed) Put(typing_.Convert(text_, *typed));
}

bool Editor::PickDate(int x, int y) {
  Sync();
  if (read_only_ || !settings_.live_preview || !Contains(x, y)) return false;
  const auto hit = HitAt(x, y);
  if (hit.inset != nullptr) return false;
  for (const auto& date : live_.dates) {
    if (hit.begin != date.begin || hit.end != date.end) continue;
    Select(date.end, false);
    return true;
  }
  return false;
}

void Editor::Adopt(std::string_view contents) {
  Put(markdown::EditBetween(text_, contents, cursor_));
}

void Editor::ToggleTask() {
  if (read_only_) return;
  Sync();
  const auto line = LineOf(cursor_);
  for (const auto& glyph : live_.glyphs) {
    if (glyph.kind == Glyph::Kind::kTask && LineOf(glyph.begin) == line) {
      return Tick(glyph);
    }
  }
  message_ = Tr("No task on this line");
}

// Moving --------------------------------------------------------------------

void Editor::Select(std::size_t cursor, bool extend) {
  if (!extend) anchor_ = cursor;
  cursor_ = cursor;
  follow_ = true;
  select_begin_ = std::min(anchor_, cursor_);
  select_end_ = std::max(anchor_, cursor_);
}

void Editor::GoRows(int rows, bool extend) {
  Sync();
  auto index = LineOf(cursor_);
  auto line = Lay(index);
  auto spot = Locate(line, index, cursor_);
  if (cursor_ != column_at_) column_ = spot.x;
  const int step = rows < 0 ? -1 : 1;
  for (; rows != 0; rows -= step) {
    if (step < 0 ? spot.row > 0 : spot.row + 1 < line.Steps()) {
      spot.row = step < 0 ? spot.row - 1 : spot.row + 1;
      continue;
    }
    auto next = index;
    Line other;
    while (other.Steps() == 0 &&
           (step < 0 ? next > 0 : next + 1 < lines_.size())) {
      next = step < 0 ? next - 1 : next + 1;
      other = Lay(next);
    }
    if (other.Steps() == 0) break;
    index = next;
    line = std::move(other);
    spot.row = step < 0 ? line.Steps() - 1 : 0;
  }
  if (line.rows.empty()) {
    // Into a drawing, by the side one comes from.
    index = LineOf(step < 0 ? line.inset->end : line.inset->begin);
    line = Lay(index, /*folds=*/false);
    spot.row = step < 0 ? line.rows.size() - 1 : 0;
  }
  Select(HitIn(line, spot.row, column_).begin, extend);
  column_at_ = cursor_;
}

Editor::Move Editor::ParseMove(const Event& event) {
  const std::pair<const Event*, char> plain[] = {
      {&Event::ArrowUp, 'A'},    {&Event::ArrowDown, 'B'},
      {&Event::ArrowRight, 'C'}, {&Event::ArrowLeft, 'D'},
      {&Event::Home, 'H'},       {&Event::End, 'F'},
      {&Event::PageUp, '5'},     {&Event::PageDown, '6'}};
  for (const auto& [known, key] : plain) {
    if (event == *known) return {key, false, false};
  }
  // With modifiers: ESC [ 1 ; m X, or ESC [ 5 ; m ~ for the page keys.
  const std::string& input = event.input();
  if (input.size() != 6 || !input.starts_with("\x1b[") || input[3] != ';') {
    return {};
  }
  const int modifiers = input[4] - '1';
  if (modifiers < 1 || modifiers > 7 || (modifiers & 2) != 0) return {};
  const char key = input[5] == '~' ? input[2] : input[5];
  if (std::string_view("ABCDHF56").find(key) == std::string_view::npos) {
    return {};
  }
  return {key, (modifiers & 1) != 0, (modifiers & 4) != 0};
}

void Editor::Go(const Move& move) {
  Sync();
  const bool extend = move.shift && !settings_.vim_mode;
  const auto line = LineOf(cursor_);
  const int page = std::max(height_ - 1, 1);
  switch (move.key) {
    case 'A':
      return GoRows(-1, extend);
    case 'B':
      return GoRows(1, extend);
    case '5':
    case '6':
      Scroll(move.key == '6' ? 1 : -1);
      return GoRows(move.key == '6' ? page : -page, extend);
    case 'H':
      return Select(move.ctrl ? 0 : lines_[line], extend);
    case 'F':
      return Select(move.ctrl ? text_.size() : LineEnd(line), extend);
    default:
      break;
  }
  const bool forward = move.key == 'C';
  // Without Shift, the first arrow only leaves the selection.
  if (Selected() && !extend && !move.ctrl) {
    return Select(forward ? select_end_ : select_begin_, false);
  }
  if (move.ctrl) return Select(WordFrom(cursor_, forward), extend);
  Select(forward ? Next(cursor_) : Previous(cursor_), extend);
}

void Editor::Copy() {
  if (!Selected()) return;
  clipboard_ = text_.substr(select_begin_, select_end_ - select_begin_);
  host_.copy(clipboard_);
}

void Editor::SelectAll() {
  if (settings_.vim_mode && !text_.empty()) {
    if (vim_.Mode() == VimMode::kInsert) FeedVim("<Esc>");
    const auto result = vim_.Select(text_, 0, Previous(text_.size()));
    Select(result.cursor, false);
    select_begin_ = result.selection_begin;
    select_end_ = result.selection_end;
    return;
  }
  anchor_ = 0;
  Select(text_.size(), true);
}

bool Editor::Find(std::string_view needle, bool forward, bool stay) {
  if (needle.empty()) {
    Select(cursor_, false);
    return true;
  }
  const auto text = FoldCase(text_);
  const auto wanted = FoldCase(needle);
  const auto from = select_begin_;
  std::size_t at = std::string::npos;
  if (forward) {
    at = text.find(wanted, stay ? from : from + 1);
    if (at == std::string::npos) at = text.find(wanted);
  } else {
    if (from > 0) at = text.rfind(wanted, from - 1);
    if (at == std::string::npos) at = text.rfind(wanted);
  }
  if (at == std::string::npos) return false;
  anchor_ = at + wanted.size();
  // The cursor starts the match, so that Vim commands act on it.
  Select(at, true);
  return true;
}

void Editor::ReplaceMatch(std::string_view needle, std::string_view with) {
  const auto begin = select_begin_;
  const auto selected = std::string_view(text_).substr(begin, needle.size());
  if (needle.empty() || read_only_ || select_end_ - begin != needle.size() ||
      FoldCase(selected) != FoldCase(needle)) {
    return;
  }
  sealed_ = true;
  Replace(begin, select_end_, with, begin + with.size(), Kind::kOther);
  sealed_ = true;
}

int Editor::ReplaceMatches(std::string_view needle, std::string_view with) {
  if (needle.empty() || read_only_) return 0;
  const auto text = FoldCase(text_);
  const auto wanted = FoldCase(needle);
  const auto begin = text.find(wanted);
  // From the first to the last one it is a single change.
  std::string changed;
  std::size_t end = begin;
  int count = 0;
  for (auto at = begin; at != std::string::npos; at = text.find(wanted, end)) {
    changed.append(text_, end, at - end).append(with);
    end = at + wanted.size();
    ++count;
  }
  if (count == 0) return 0;
  sealed_ = true;
  Replace(begin, end, changed, begin + changed.size(), Kind::kOther);
  sealed_ = true;
  return count;
}

// Pointer -------------------------------------------------------------------

Editor::Hit Editor::HitAt(int x, int y) const {
  const int column = x - box_.x_min - Gutter() + left_;
  auto index = std::min(top_line_, lines_.size() - 1);
  auto line = Lay(index);
  auto row = top_row_ + static_cast<std::size_t>(std::max(y - box_.y_min, 0));
  while (row >= line.Height()) {
    if (index + 1 >= lines_.size()) return {text_.size(), text_.size()};
    row -= line.Height();
    line = Lay(++index);
  }
  return HitIn(line, row, column);
}

std::size_t Editor::PositionAt(int x, int y) {
  Sync();
  const auto hit = HitAt(x, y);
  return hit.cell.value_or(hit.begin);
}

std::optional<std::string> Editor::DiagramAt(int x, int y) {
  Sync();
  const auto* inset = Contains(x, y) ? HitAt(x, y).inset : nullptr;
  if (inset == nullptr || inset->kind != Inset::Kind::kDiagram) {
    return std::nullopt;
  }
  return inset->source;
}

bool Editor::PickName(int x, int y) {
  if (offered_.empty() || !names_box_.Contain(x, y)) return false;
  offer_ = names_first_ + static_cast<std::size_t>(y - names_box_.y_min);
  if (offer_ < offered_.size()) AcceptName();
  return true;
}

// Little changes, so the cursor, selection and view stay.
void Editor::Tick(const Glyph& glyph) {
  const auto anchor = anchor_;
  const auto begin = select_begin_;
  const auto end = select_end_;
  const bool follow = follow_;
  const Moment now = Now();
  const auto tick = mandua::TickTask(text_, glyph.begin, now.day);
  if (!tick) return;
  if (tick->next) {
    Put(tick->edit);
    // Places that were kept may be inside of what changed.
    message_ = ComesAgain(*tick->next, now);
    return;
  }
  Replace(tick->edit.begin, tick->edit.end, tick->edit.text, cursor_,
          Kind::kOther);
  anchor_ = anchor;
  select_begin_ = begin;
  select_end_ = end;
  follow_ = follow;
}

bool Editor::TickAt(int x, int y) {
  Sync();
  if (read_only_ || !settings_.live_preview || !Contains(x, y)) return false;
  const auto hit = HitAt(x, y);
  if (hit.inset != nullptr) return false;
  for (const auto& glyph : live_.glyphs) {
    // The blank after the box counts too, as one cell is a small target.
    if (glyph.kind == Glyph::Kind::kTask && hit.end > glyph.begin &&
        hit.begin <= glyph.end && hit.end > hit.begin) {
      offered_.clear();
      Tick(glyph);
      return true;
    }
  }
  return false;
}

bool Editor::TickTask(std::size_t index, std::size_t count) {
  Sync();
  std::vector<Glyph> tasks;
  std::copy_if(live_.glyphs.begin(), live_.glyphs.end(),
               std::back_inserter(tasks), [](const Glyph& glyph) {
                 return glyph.kind == Glyph::Kind::kTask;
               });
  if (read_only_ || tasks.size() != count || index >= count) return false;
  Tick(tasks[index]);
  return true;
}

void Editor::Press(int x, int y, bool word) {
  Sync();
  const auto shown = Shown();
  pressed_ = HitAt(x, y);
  SetEditing(true);
  offered_.clear();
  message_.clear();
  held_ = shown;
  if (word && pressed_.inset == nullptr && pressed_.end > pressed_.begin) {
    const int kind = Class(text_[pressed_.begin]);
    while (pressed_.begin > 0 && Class(text_[pressed_.begin - 1]) == kind) {
      --pressed_.begin;
    }
    while (pressed_.end < text_.size() && Class(text_[pressed_.end]) == kind) {
      ++pressed_.end;
    }
    return Drag(x, y);
  }
  if (!Inserting()) vim_.Reset();
  // The form opens over the table, which stays drawn.
  if (pressed_.cell && !read_only_) return Select(cursor_, false);
  const auto at = pressed_.cell.value_or(pressed_.begin);
  Select(Inserting() ? at : Vim::Rest(text_, at), false);
  NoticeDate();
}

void Editor::Drag(int x, int y) {
  if (!held_) return;
  Sync();
  if (y < box_.y_min || y > box_.y_max) {
    ScrollRows(y < box_.y_min ? -1 : 1);
    y = std::clamp(y, box_.y_min, box_.y_max);
  }
  // The characters at both ends are included, as terminals do.
  const auto hit = HitAt(x, y);
  // Within a table, the pointer only shook.
  if (hit.cell && hit.inset == pressed_.inset) return;
  const auto begin = std::min(hit.begin, pressed_.begin);
  const auto end = std::max(hit.end, pressed_.end);
  const bool back = hit.begin < pressed_.begin;
  if (begin == end) return Select(begin, false);
  if (settings_.vim_mode) {
    if (vim_.Mode() == VimMode::kInsert) FeedVim("<Esc>");
    const auto last = Previous(end);
    const auto result =
        vim_.Select(text_, back ? last : begin, back ? begin : last);
    Select(result.cursor, false);
    select_begin_ = result.selection_begin;
    select_end_ = result.selection_end;
    return;
  }
  anchor_ = back ? end : begin;
  Select(back ? begin : end, true);
}

void Editor::Release() {
  held_.reset();
}

// Keys ----------------------------------------------------------------------

bool Editor::OnEvent(Event event) {
  const bool handled = HandleKey(event);
  NoticeDate();
  return handled;
}

bool Editor::HandleKey(const Event& event) {
  Sync();
  message_.clear();
  // Also when the end of a click never arrived.
  held_.reset();
  follow_ = true;
  if (HandleNames(event)) return true;
  if (event == Event::CtrlZ || event == Event::CtrlY) {
    event == Event::CtrlZ ? Undo() : Redo();
    return true;
  }
  if (event == Event::CtrlC || event == Event::CtrlX) {
    Copy();
    // A terminal may refuse the text, so having taken it is told.
    if (event == Event::CtrlC && Selected()) message_ = Tr("Copied");
    if (event == Event::CtrlX && Selected() && !read_only_) {
      if (!Inserting()) vim_.Reset();
      Insert("");
    }
    return true;
  }
  if (event == Event::CtrlV) {
    Paste(clipboard_);
    return true;
  }
  if (settings_.vim_mode && HandleVim(event)) return true;
  if (event == Event::Escape) {
    if (!Selected()) {
      if (settings_.vim_mode || Navigating()) return false;
      CloseStep();
      navigating_ = true;
      return true;
    }
    Select(cursor_, false);
    return true;
  }
  if (Navigating() && HandleNavigation(event)) return true;
  if (const auto move = ParseMove(event); move.key != 0) {
    Go(move);
    if (!Inserting()) Select(Vim::Rest(text_, cursor_), false);
    return true;
  }
  if (event == Event::CtrlA && !settings_.vim_mode) {
    SelectAll();
    return true;
  }
  const bool types = event.is_character() || event == Event::Return ||
                     event == Event::Backspace || event == Event::Delete ||
                     event == Event::Tab || event == Event::TabReverse;
  if (!types || !Inserting()) return false;
  if (read_only_) {
    message_ = Tr("Read-only: not a text note");
  } else if (event == Event::Return) {
    Break();
  } else if (event == Event::Backspace || event == Event::Delete) {
    Erase(event == Event::Delete);
  } else if (event == Event::Tab || event == Event::TabReverse) {
    Indent(event == Event::Tab);
  } else {
    Insert(event.character());
    typing_.Type(cursor_);
    if (event.character() == "[") OfferNames();
  }
  FilterNames();
  return true;
}

// Takes the keys that would otherwise change the note.
bool Editor::HandleNavigation(const Event& event) {
  const bool edits = event == Event::Return || event == Event::Character('i');
  if (!edits && !event.is_character() && event != Event::Backspace &&
      event != Event::Delete && event != Event::Tab &&
      event != Event::TabReverse) {
    return false;
  }
  if (read_only_) {
    message_ = Tr("Read-only: not a text note");
  } else if (edits) {
    navigating_ = false;
  } else {
    message_ = Tr("Press i to edit");
  }
  return true;
}

bool Editor::HandleVim(const Event& event) {
  const std::pair<const Event*, std::string_view> named[] = {
      {&Event::CtrlD, "<C-d>"},        {&Event::CtrlU, "<C-u>"},
      {&Event::CtrlR, "<C-r>"},        {&Event::Escape, "<Esc>"},
      {&Event::Return, "<CR>"},        {&Event::Backspace, "<BS>"},
      {&Event::Delete, "<Del>"},       {&Event::ArrowLeft, "<Left>"},
      {&Event::ArrowRight, "<Right>"}, {&Event::ArrowUp, "<Up>"},
      {&Event::ArrowDown, "<Down>"}};
  std::string key = event.is_character() ? event.character() : "";
  for (const auto& [known, name] : named) {
    if (event == *known) key = name;
  }
  if (vim_.Mode() == VimMode::kInsert && key != "<Esc>") return false;
  if (key.empty()) {
    // Other keys would lose what is selected or typed.
    return vim_.Mode() != VimMode::kNormal || !vim_.Prompt().empty() ||
           event == Event::Tab || event == Event::TabReverse;
  }
  return FeedVim(key);
}

bool Editor::FeedVim(std::string_view key) {
  if (key == "<C-d>" || key == "<C-u>") {
    // Half of what is on screen, where a long line takes several rows.
    const auto half = static_cast<std::size_t>(std::max(height_ / 2, 1));
    const auto from = LineOf(cursor_);
    auto line = from;
    for (std::size_t rows = 0; rows < half; rows += Lay(line).Height()) {
      if (key == "<C-d>" ? line + 1 >= lines_.size() : line == 0) break;
      line = key == "<C-d>" ? line + 1 : line - 1;
    }
    vim_.SetHalfPage(
        std::max<std::size_t>(line > from ? line - from : from - line, 1));
  }
  const VimMode before = vim_.Mode();
  const auto result = vim_.Key(key, text_, cursor_);
  if (!result.handled) return false;
  message_ = result.message;
  const VimMode mode = vim_.Mode();
  if (read_only_ && (result.edit || mode == VimMode::kInsert)) {
    vim_.Reset();
    message_ = Tr("Read-only: not a text note");
    return true;
  }
  // Entering Insert mode and everything typed in it undo as one step.
  if (before != VimMode::kInsert && mode == VimMode::kInsert) OpenStep();
  if (result.edit) {
    Replace(result.edit->begin, result.edit->end, result.edit->text,
            result.cursor, Kind::kOther);
  }
  if (before == VimMode::kInsert && mode != VimMode::kInsert) CloseStep();
  Select(result.cursor, false);
  select_begin_ = result.selection_begin;
  select_end_ = result.selection_end;
  if (result.history == VimResult::History::kUndo) Undo();
  if (result.history == VimResult::History::kRedo) Redo();
  if (result.command) host_.run(*result.command);
  return true;
}

std::string Editor::ModeName() const {
  if (!settings_.vim_mode) return Navigating() ? Tr("NAVIGATE") : Tr("EDIT");
  switch (vim_.Mode()) {
    case VimMode::kInsert:
      return Tr("INSERT");
    case VimMode::kVisual:
      return Tr("VISUAL");
    case VimMode::kVisualLine:
      return Tr("VISUAL LINE");
    default:
      return Tr("NORMAL");
  }
}

// Note names ----------------------------------------------------------------

void Editor::OfferNames() {
  if (cursor_ < 2 || text_[cursor_ - 2] != '[') return;
  names_ = host_.names();
  names_from_ = cursor_;
  offer_ = 0;
  offered_ = names_;
}

void Editor::FilterNames() {
  if (offered_.empty()) return;
  offered_.clear();
  if (cursor_ < names_from_) return;
  const auto typed =
      std::string_view(text_).substr(names_from_, cursor_ - names_from_);
  if (typed.find_first_of("]|\n") != std::string_view::npos) return;
  offered_ = FuzzyFilter(names_, typed);
  offer_ = 0;
}

void Editor::AcceptName() {
  const auto name = offered_[offer_] + "]]";
  offered_.clear();
  const bool closed = std::string_view(text_).substr(cursor_).starts_with("]]");
  Replace(names_from_, closed ? cursor_ + 2 : cursor_, name,
          names_from_ + name.size(), Kind::kOther);
}

bool Editor::HandleNames(const Event& event) {
  if (offered_.empty()) return false;
  if (event == Event::Escape) {
    offered_.clear();
  } else if (event == Event::ArrowDown) {
    offer_ = (offer_ + 1) % offered_.size();
  } else if (event == Event::ArrowUp) {
    offer_ = (offer_ + offered_.size() - 1) % offered_.size();
  } else if (event == Event::Return || event == Event::Tab) {
    AcceptName();
  } else {
    // Anything but typing leaves the list.
    if (!event.is_character() && event != Event::Backspace) offered_.clear();
    return false;
  }
  return true;
}

}  // namespace mandua
