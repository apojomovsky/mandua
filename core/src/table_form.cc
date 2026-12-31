#include "mandua/table_form.h"

#include <algorithm>
#include <utility>

#include "mandua/language.h"
#include "mandua/live_view.h"
#include "mandua/table.h"
#include "mandua/text.h"

namespace mandua {
namespace {

using markdown::Inset;
using markdown::Side;

constexpr std::size_t kLeast = 3;
constexpr std::size_t kWidest = 40;
constexpr std::string_view kBlank = " \t";

std::string_view Trimmed(std::string_view text) {
  const auto begin = text.find_first_not_of(kBlank);
  if (begin == std::string_view::npos) return {};
  return text.substr(begin, text.find_last_not_of(kBlank) - begin + 1);
}

std::size_t SlashesBefore(std::string_view text, std::size_t at) {
  std::size_t count = 0;
  while (count < at && text[at - count - 1] == '\\') ++count;
  return count;
}

// A bar is escaped only in the file.
std::string Read(std::string_view cell) {
  std::string text;
  for (std::size_t i = 0; i < cell.size(); ++i) {
    if (cell[i] == '|' && SlashesBefore(cell, i) % 2 == 1) text.pop_back();
    text += cell[i];
  }
  return text;
}

// Code that ends in another cell would take the bars between them.
bool Closes(std::string_view text, std::size_t at, std::size_t size) {
  for (at += size; (at = text.find('`', at)) != std::string_view::npos;) {
    const auto end = std::min(text.find_first_not_of('`', at), text.size());
    if (end - at == size) return true;
    at = end;
  }
  return false;
}

std::string Escaped(std::string_view text) {
  std::string cell;
  // What is left of a mark that belongs to code.
  std::size_t marks = 0;
  std::size_t closes = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const bool escaped = SlashesBefore(text, i) % 2 == 1;
    if (text[i] == '|' && !escaped) cell += '\\';
    if (text[i] == '`' && marks == 0) {
      const auto end = std::min(text.find_first_not_of('`', i), text.size());
      const auto size = end - i;
      if (closes == size) {
        closes = 0;
        marks = size;
      } else if (closes > 0) {
        marks = size;
      } else if (!escaped && Closes(text, i, size)) {
        closes = size;
        marks = size;
      } else if (!escaped) {
        cell += '\\';
      }
    }
    if (text[i] == '`' && marks > 0) --marks;
    cell += text[i];
  }
  return cell;
}

std::string Clean(std::string_view text) {
  std::string line(text);
  std::replace_if(
      line.begin(), line.end(),
      [](char c) {
        return c == '\n' || c == '\r';
      },
      ' ');
  return line;
}

std::vector<std::string> LinesOf(std::string_view text) {
  std::vector<std::string> lines;
  while (true) {
    const auto stop = text.find('\n');
    auto line = text.substr(0, stop);
    if (line.ends_with('\r')) line.remove_suffix(1);
    lines.emplace_back(line);
    if (stop == std::string_view::npos) return lines;
    text.remove_prefix(stop + 1);
  }
}

std::vector<std::string> CellsOf(std::string_view line, std::size_t at) {
  std::vector<std::string> cells;
  for (const Span& cell : markdown::CellsIn(line, at)) {
    cells.push_back(
        Read(Trimmed(line.substr(cell.begin, cell.end - cell.begin))));
  }
  return cells;
}

std::vector<Inset> TablesOf(std::string_view source) {
  auto insets = markdown::ViewLive(source).insets;
  std::erase_if(insets, [](const Inset& inset) {
    return inset.kind != Inset::Kind::kTable;
  });
  return insets;
}

std::string EndOfLines(std::string_view source) {
  const auto stop = source.find('\n');
  const bool carriage =
      stop != std::string_view::npos && stop > 0 && source[stop - 1] == '\r';
  return carriage ? "\r\n" : "\n";
}

// A line of a note, without its end.
struct Line {
  std::size_t begin;
  std::size_t end;
  std::string_view text;
  [[nodiscard]] bool Blank() const { return Trimmed(text).empty(); }
  [[nodiscard]] std::size_t Indent() const {
    return std::min(text.find_first_not_of(' '), text.size());
  }
};

std::vector<Line> Split(std::string_view source) {
  std::vector<Line> lines;
  for (std::size_t begin = 0;;) {
    const auto stop = std::min(source.find('\n', begin), source.size());
    const auto end = stop > begin && source[stop - 1] == '\r' ? stop - 1 : stop;
    lines.push_back({begin, end, source.substr(begin, end - begin)});
    if (stop == source.size()) return lines;
    begin = stop + 1;
  }
}

// How many blanks make a line belong to the item that this one begins, or 0.
std::size_t ItemIndent(std::string_view text) {
  const auto at = std::min(text.find_first_not_of(' '), text.size());
  auto end = std::min(text.find_first_not_of("0123456789", at), text.size());
  if (end == text.size() || end - at > 9) return 0;
  const char mark = text[end];
  const bool item = end > at ? mark == '.' || mark == ')'
                             : mark == '-' || mark == '*' || mark == '+';
  if (!item || ++end == text.size() || text[end] != ' ') return 0;
  return end + 1;
}

// The fence that a line has, such as "```".
std::string_view FenceOf(std::string_view text) {
  if (const auto indent = ItemIndent(text)) text.remove_prefix(indent);
  text = Trimmed(text);
  if (text.empty() || (text.front() != '`' && text.front() != '~')) return {};
  const auto size = std::min(text.find_first_not_of(text.front()), text.size());
  return size < 3 ? std::string_view() : text.substr(0, size);
}

// Where something new goes to be below what is at a place, and how far in.
struct Gap {
  std::size_t line;
  std::size_t indent;
};

Gap BelowOf(const std::vector<Line>& lines, std::size_t cursor) {
  std::size_t at = 0;
  while (at + 1 < lines.size() && lines[at + 1].begin <= cursor) ++at;
  // Code goes on to its other fence, also through empty lines.
  std::string_view open;
  std::optional<std::size_t> code;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const auto fence = FenceOf(lines[i].text);
    if (open.empty()) {
      if (i > at) break;
      if (!fence.empty()) open = fence;
      continue;
    }
    if (!fence.empty() && fence.front() == open.front() &&
        fence.size() >= open.size() &&
        Trimmed(lines[i].text).size() == fence.size()) {
      open = {};
      if (i >= at) {
        code = i;
        break;
      }
    } else if (i + 1 == lines.size()) {
      code = i;
    }
  }
  if (code) {
    std::size_t indent = lines[at].Indent();
    for (std::size_t i = at + 1; i-- > 0;) {
      if (FenceOf(lines[i].text).empty()) continue;
      const auto item = ItemIndent(lines[i].text);
      indent = item > 0 ? item : lines[i].Indent();
      if (i < at || item > 0) break;
    }
    return {*code, indent};
  }
  if (lines[at].Blank()) return {at, 0};
  // The item that it belongs to, if any.
  std::size_t indent = 0;
  std::size_t inside = lines[at].Indent();
  bool apart = false;
  for (std::size_t i = at + 1; i-- > 0;) {
    if (lines[i].Blank()) {
      apart = true;
      continue;
    }
    const auto item = ItemIndent(lines[i].text);
    if (item > 0 && (i == at || !apart || inside >= item)) {
      indent = item;
      break;
    }
    if (apart && inside == 0) break;
  }
  while (at + 1 < lines.size() && !lines[at + 1].Blank() &&
         ItemIndent(lines[at + 1].text) == 0) {
    ++at;
  }
  return {at, indent};
}

}  // namespace

TableForm::TableForm() {
  now_.columns.resize(3);
  now_.rows.resize(2);
  for (Row& row : now_.rows) row.cells.resize(3);
  now_.rows.back().spare = true;
  before_ = now_;
}

std::optional<TableForm> TableForm::Open(std::string_view source,
                                         std::size_t at) {
  const auto tables = TablesOf(source);
  const auto found =
      std::find_if(tables.begin(), tables.end(), [&](const Inset& table) {
        return at >= table.begin && at <= table.end;
      });
  if (found == tables.end()) return std::nullopt;
  TableForm form;
  form.text_ = found->source;
  form.number_ = static_cast<std::size_t>(found - tables.begin());
  form.tables_ = tables.size();
  form.equal_before_ = static_cast<std::size_t>(
      std::count_if(tables.begin(), found, [&](const Inset& table) {
        return table.source == form.text_;
      }));
  form.end_ = EndOfLines(form.text_);
  form.lines_ = LinesOf(form.text_);
  const std::string& names = form.lines_.at(0);
  const std::string& dashes = form.lines_.at(1);
  form.first_ = names.substr(0, markdown::SkipMarkers(names, 0));
  form.others_ = dashes.substr(
      0, std::min(dashes.find_first_not_of(kBlank), dashes.size()));

  State& state = form.now_;
  state = {};
  std::vector<std::size_t> widths;
  for (const Span& cell : markdown::CellsIn(dashes, 0)) {
    const auto text = Trimmed(
        std::string_view(dashes).substr(cell.begin, cell.end - cell.begin));
    Column column;
    column.from = state.columns.size();
    const bool left = text.starts_with(':');
    const bool right = text.ends_with(':');
    column.side = right ? left ? Side::kCentre : Side::kRight : Side::kLeft;
    column.colon = left && !right;
    state.columns.push_back(column);
    widths.push_back(std::max(text.size(), kLeast));
  }
  const std::size_t count = state.columns.size();
  std::size_t most = count;
  for (std::size_t i = 0; i < form.lines_.size(); ++i) {
    if (i == 1) continue;
    Row row;
    row.from = i;
    row.cells =
        CellsOf(form.lines_[i], i == 0 ? form.first_.size() : std::size_t{0});
    most = std::max(most, row.cells.size());
    state.rows.push_back(std::move(row));
  }
  if (most > kMostColumns) return std::nullopt;
  for (std::size_t i = count; i < most; ++i) state.columns.emplace_back();
  form.had_more_ = most > count;
  for (Row& row : state.rows) row.cells.resize(most);
  if (state.rows.size() == 1) {
    state.rows.push_back({std::vector<std::string>(most), {}, true});
  }

  // It is aligned if it would be written the same.
  if (!form.had_more_) {
    bool same = dashes == form.others_ + form.DashesOf(state.columns, widths);
    for (const Row& row : state.rows) {
      if (!row.from) continue;
      const auto line = (*row.from == 0 ? form.first_ : form.others_) +
                        form.LineOf(row, widths, nullptr);
      same = same && line == form.lines_[*row.from];
    }
    if (same) form.widths_ = widths;
  }

  // The cell at that place.
  const std::size_t inside = at - found->begin;
  const auto line = static_cast<std::size_t>(std::count(
      form.text_.begin(),
      form.text_.begin() + static_cast<std::ptrdiff_t>(inside), '\n'));
  if (line != 1) {
    const auto start =
        inside == 0 ? std::string::npos : form.text_.rfind('\n', inside - 1);
    const auto column = inside - (start == std::string::npos ? 0 : start + 1);
    state.at.row = line == 0 ? 0 : line - 1;
    const auto cells = markdown::CellsIn(
        form.lines_[line], line == 0 ? form.first_.size() : std::size_t{0});
    for (std::size_t i = 0; i < std::min(cells.size(), most); ++i) {
      if (column >= cells[i].begin) state.at.column = i;
    }
  }
  form.before_ = state;
  return form;
}

std::string TableForm::NameOf(std::size_t column) const {
  const std::string name(Trimmed(now_.rows.at(0).cells.at(column)));
  return name.empty() ? Tr("Column {0}", column + 1) : name;
}

std::string TableForm::NameOf(Spot spot) const {
  if (spot.row == 0) return Tr("Name of column {0}", spot.column + 1);
  return Tr("{0}, row {1}", NameOf(spot.column), spot.row);
}

std::string TableForm::Size() const {
  const auto rows = Rows() - 1;
  return Trn(Columns(), "{0} column", "{0} columns") + ", " +
         Trn(rows, "{0} row", "{0} rows");
}

void TableForm::GoTo(Spot spot) {
  spot.row = std::min(spot.row, Rows() - 1);
  spot.column = std::min(spot.column, Columns() - 1);
  if (spot == now_.at) return;
  now_.at = spot;
  typing_.reset();
}

void TableForm::Next() {
  Spot spot = now_.at;
  if (++spot.column == Columns()) {
    spot.column = 0;
    if (++spot.row == Rows()) {
      Remember();
      now_.rows.push_back({std::vector<std::string>(Columns()), {}, true});
    }
  }
  GoTo(spot);
}

void TableForm::Back() {
  Spot spot = now_.at;
  if (spot.column > 0) {
    --spot.column;
  } else if (spot.row > 0) {
    --spot.row;
    spot.column = Columns() - 1;
  }
  GoTo(spot);
}

bool TableForm::Below() {
  Spot spot = now_.at;
  if (++spot.row == Rows()) {
    if (Empty(now_.rows.back())) return false;
    Remember();
    now_.rows.push_back({std::vector<std::string>(Columns()), {}, true});
  }
  GoTo(spot);
  return true;
}

void TableForm::Write(std::string_view text) {
  std::string& cell = now_.rows[now_.at.row].cells[now_.at.column];
  std::string line = Clean(text);
  if (line == cell) return;
  if (typing_ != now_.at) Remember();
  typing_ = now_.at;
  redo_.clear();
  now_.rows[now_.at.row].cells[now_.at.column] = std::move(line);
}

void TableForm::AddRow(bool above) {
  Remember();
  const std::size_t row =
      std::max<std::size_t>(now_.at.row + (above ? 0 : 1), 1);
  now_.rows.insert(now_.rows.begin() + static_cast<std::ptrdiff_t>(row),
                   Row{std::vector<std::string>(Columns()), {}, false});
  now_.at.row = row;
}

void TableForm::MoveRow(int by) {
  const auto from = static_cast<std::ptrdiff_t>(now_.at.row);
  const auto to = from + by;
  if (by == 0 || from == 0 || to < 1 ||
      to >= static_cast<std::ptrdiff_t>(Rows())) {
    return;
  }
  Remember();
  Row row = std::move(now_.rows[now_.at.row]);
  now_.rows.erase(now_.rows.begin() + from);
  now_.rows.insert(now_.rows.begin() + to, std::move(row));
  now_.at.row = static_cast<std::size_t>(to);
}

void TableForm::DeleteRow() {
  if (now_.at.row == 0) return;
  Remember();
  now_.rows.erase(now_.rows.begin() + static_cast<std::ptrdiff_t>(now_.at.row));
  // There is always one to write in.
  if (Rows() == 1) {
    now_.rows.push_back({std::vector<std::string>(Columns()), {}, true});
  }
  now_.at.row = std::min(now_.at.row, Rows() - 1);
}

void TableForm::AddColumn(bool left) {
  if (Columns() >= kMostColumns) return;
  Remember();
  const std::size_t column = now_.at.column + (left ? 0 : 1);
  const auto place = static_cast<std::ptrdiff_t>(column);
  now_.columns.insert(now_.columns.begin() + place, Column());
  for (Row& row : now_.rows) row.cells.emplace(row.cells.begin() + place);
  now_.at.column = column;
}

void TableForm::MoveColumn(int by) {
  const auto from = static_cast<std::ptrdiff_t>(now_.at.column);
  const auto to = from + by;
  if (by == 0 || to < 0 || to >= static_cast<std::ptrdiff_t>(Columns())) {
    return;
  }
  Remember();
  const auto move = [&](auto& items) {
    auto item = std::move(items[now_.at.column]);
    items.erase(items.begin() + from);
    items.insert(items.begin() + to, std::move(item));
  };
  move(now_.columns);
  for (Row& row : now_.rows) move(row.cells);
  now_.at.column = static_cast<std::size_t>(to);
}

void TableForm::DeleteColumn() {
  if (Columns() == 1) return;
  Remember();
  const auto place = static_cast<std::ptrdiff_t>(now_.at.column);
  now_.columns.erase(now_.columns.begin() + place);
  for (Row& row : now_.rows) row.cells.erase(row.cells.begin() + place);
  now_.at.column = std::min(now_.at.column, Columns() - 1);
}

void TableForm::SetSide(Side side) {
  if (now_.columns[now_.at.column].side == side) return;
  Remember();
  now_.columns[now_.at.column].side = side;
  now_.columns[now_.at.column].colon = false;
}

bool TableForm::Letter(char key) {
  switch (key) {
    case 'R':
      AddRow();
      return true;
    case 'C':
      AddColumn();
      return true;
    case 'D':
      DeleteRow();
      return true;
    case 'X':
      DeleteColumn();
      return true;
    case 'A': {
      const Side side = SideOf(now_.at.column);
      SetSide(side == Side::kLeft     ? Side::kCentre
              : side == Side::kCentre ? Side::kRight
                                      : Side::kLeft);
      return true;
    }
    default:
      return false;
  }
}

std::vector<markdown::Span> TableForm::Looks(Spot spot) const {
  const std::string cell = Escaped(Trimmed(Cell(spot)));
  if (cell.empty()) return {};
  // Alone it could be a title or a list.
  const auto blocks = markdown::Parse("| " + cell + " |\n| --- |");
  const auto tables = markdown::TablesIn(blocks);
  if (tables.empty()) return {};
  return tables[0]->children.at(0).children.at(0).spans;
}

bool TableForm::Undo() {
  if (undo_.empty()) return false;
  redo_.push_back(std::move(now_));
  now_ = std::move(undo_.back());
  undo_.pop_back();
  typing_.reset();
  return true;
}

bool TableForm::Redo() {
  if (redo_.empty()) return false;
  undo_.push_back(std::move(now_));
  now_ = std::move(redo_.back());
  redo_.pop_back();
  typing_.reset();
  return true;
}

void TableForm::Remember() {
  undo_.push_back(now_);
  redo_.clear();
  typing_.reset();
}

bool TableForm::Empty(const Row& row) const {
  return std::all_of(row.cells.begin(), row.cells.end(),
                     [](const std::string& cell) {
                       return Trimmed(cell).empty();
                     });
}

std::vector<const TableForm::Row*> TableForm::Kept(const State& state) const {
  std::vector<const Row*> rows;
  for (const Row& row : state.rows) {
    if (!row.spare || !Empty(row)) rows.push_back(&row);
  }
  return rows;
}

bool TableForm::Changed() const {
  if (now_.columns != before_.columns) return true;
  const auto rows = Kept(now_);
  const auto before = Kept(before_);
  return !std::equal(rows.begin(), rows.end(), before.begin(), before.end(),
                     [](const Row* one, const Row* other) {
                       return one->cells == other->cells &&
                              one->from == other->from;
                     });
}

std::string TableForm::LineOf(const Row& row,
                              const std::vector<std::size_t>& widths,
                              std::size_t* at) const {
  std::string line = "|";
  for (std::size_t i = 0; i < row.cells.size(); ++i) {
    const std::string cell = Escaped(Trimmed(row.cells[i]));
    const std::size_t width = ColumnsOf(cell);
    const std::size_t wanted = i < widths.size() ? widths[i] : 0;
    const std::size_t free = wanted > width ? wanted - width : 0;
    const Side side = widths.empty() ? Side::kLeft : now_.columns.at(i).side;
    const std::size_t before = side == Side::kRight    ? free
                               : side == Side::kCentre ? free / 2
                                                       : 0;
    line += ' ' + std::string(before, ' ');
    if (at != nullptr && i == now_.at.column) *at = line.size();
    line += cell + std::string(free - before, ' ') + " |";
  }
  return line;
}

std::string TableForm::DashesOf(const std::vector<Column>& columns,
                                const std::vector<std::size_t>& widths) const {
  std::string line = "|";
  for (std::size_t i = 0; i < columns.size(); ++i) {
    std::string dashes(i < widths.size() ? widths[i] : kLeast, '-');
    const Column& column = columns[i];
    if (column.side == Side::kCentre || column.colon) dashes.front() = ':';
    if (column.side != Side::kLeft) dashes.back() = ':';
    line += ' ' + dashes + " |";
  }
  return line;
}

TableForm::Written TableForm::Align(const State& state,
                                    const std::string& first,
                                    const std::string& others,
                                    const std::string& end) const {
  const auto rows = Kept(state);
  std::vector<std::size_t> widths(state.columns.size(), kLeast);
  for (const Row* row : rows) {
    for (std::size_t i = 0; i < widths.size(); ++i) {
      const auto width = ColumnsOf(Escaped(Trimmed(row->cells[i])));
      if (width <= kWidest) widths[i] = std::max(widths[i], width);
    }
  }
  Written written;
  for (const Row* row : rows) {
    const bool names = row == rows.front();
    const std::string start = names ? first : end + others;
    std::size_t at = 0;
    const std::string line = LineOf(*row, widths, &at);
    if (row == &state.rows[state.at.row]) {
      written.at = written.text.size() + start.size() + at;
    }
    written.text += start + line;
    if (names) written.text += end + others + DashesOf(state.columns, widths);
  }
  return written;
}

TableForm::Written TableForm::Rewrite() const {
  // Moving a column changes every line, and so does adding one.
  bool whole = now_.columns.size() != before_.columns.size() || had_more_;
  for (std::size_t i = 0; !whole && i < now_.columns.size(); ++i) {
    whole = now_.columns[i].from != i;
  }
  const auto rows = Kept(now_);
  const auto as_before = [&](const Row& row) {
    if (!row.from) return false;
    return row.cells == before_.rows[*row.from == 0 ? 0 : *row.from - 1].cells;
  };
  if (!widths_.empty()) {
    for (const Row* row : rows) {
      if (whole || as_before(*row)) continue;
      for (std::size_t i = 0; i < widths_.size(); ++i) {
        const auto width = ColumnsOf(Escaped(Trimmed(row->cells[i])));
        whole = whole || (width > widths_[i] && width <= kWidest);
      }
    }
  }
  if (whole) return Align(now_, first_, others_, end_);
  Written written;
  for (const Row* row : rows) {
    const bool names = row == rows.front();
    const std::string& start = names ? first_ : others_;
    std::string line;
    std::size_t at = 0;
    if (as_before(*row)) {
      line = lines_[*row->from];
      const auto cells =
          markdown::CellsIn(line, names ? first_.size() : std::size_t{0});
      const auto column = std::min(now_.at.column, cells.size() - 1);
      const auto text = line.find_first_not_of(kBlank, cells[column].begin);
      at = std::min(text, cells[column].end);
    } else {
      line = LineOf(*row, widths_, &at);
      line = start + line;
      at += start.size();
    }
    if (!names) written.text += end_;
    if (row == &now_.rows[now_.at.row]) written.at = written.text.size() + at;
    written.text += line;
    if (!names) continue;
    bool same = true;
    for (std::size_t i = 0; i < now_.columns.size(); ++i) {
      same = same && now_.columns[i] == before_.columns[i];
    }
    written.text +=
        end_ + (same ? lines_[1] : others_ + DashesOf(now_.columns, widths_));
  }
  return written;
}

std::string TableForm::Notice(Place place) {
  switch (place) {
    case Place::kThere:
      return "";
    case Place::kBelow:
      return Tr("The table changed meanwhile. Yours is below it");
    case Place::kAtEnd:
      return Tr("The table is gone. Yours is at the end of the note");
  }
  return "";
}

std::string TableForm::Alone() const {
  return Align(now_, "", "", "\n").text + "\n";
}

std::optional<TableForm::Saved> TableForm::Save(std::string_view source,
                                                std::size_t cursor) const {
  if (!Changed()) return std::nullopt;
  Saved saved;
  // Below a line, with an empty one at each side.
  const auto insert = [&](const std::vector<Line>& lines, Gap gap) {
    const std::string end =
        source.find('\n') == std::string_view::npos ? end_ : EndOfLines(source);
    const std::string indent(gap.indent, ' ');
    const Written table = Align(now_, indent, indent, end);
    const Line& line = lines[gap.line];
    std::string before;
    std::size_t at = line.end;
    if (line.Blank()) {
      at = line.begin;
      const bool apart = gap.line == 0 || lines[gap.line - 1].Blank();
      if (!apart) before = end;
    } else {
      before = end + end;
    }
    std::size_t next = gap.line + 1;
    while (next < lines.size() && lines[next].Blank()) ++next;
    // The cursor goes after an empty line, as text right below is a row.
    if (next >= lines.size()) {
      const std::string text = before + table.text + end + end;
      const std::size_t place = at + text.size();
      saved.edit = {at, source.size(), text, place, place};
      return;
    }
    const std::string text =
        before + table.text + (next == gap.line + 1 ? end : "");
    const std::size_t place = lines[next].begin + text.size();
    saved.edit = {at, at, text, place, place};
  };
  if (IsNew()) {
    const auto lines = Split(source);
    insert(lines, BelowOf(lines, std::min(cursor, source.size())));
    return saved;
  }
  const auto tables = TablesOf(source);
  const Inset* found = nullptr;
  std::size_t equal = 0;
  for (const Inset& table : tables) {
    if (table.source != text_) continue;
    found = &table;
    if (equal++ == equal_before_) break;
  }
  if (found != nullptr) {
    const Written table = Rewrite();
    // Who was elsewhere stays there, and the table goes on being drawn.
    std::size_t place = std::min(cursor, source.size());
    if (place > found->end) {
      place += table.text.size() - text_.size();
    } else if (place >= found->begin) {
      place = found->begin + table.at;
    }
    saved.edit = {found->begin, found->end, table.text, place, place};
    return saved;
  }
  // The one that it was: with the same names, or in the same place.
  for (const Inset& table : tables) {
    if (LinesOf(table.source).front() == lines_.front()) found = &table;
  }
  if (found == nullptr && tables.size() == tables_) found = &tables[number_];
  saved.place = found != nullptr ? Place::kBelow : Place::kAtEnd;
  const auto lines = Split(source);
  Gap gap{lines.size() - 1, 0};
  if (found != nullptr) {
    while (gap.line > 0 && lines[gap.line].begin > found->end) --gap.line;
    gap.indent = others_.size();
  } else {
    while (gap.line > 0 && lines[gap.line].Blank()) --gap.line;
  }
  insert(lines, gap);
  return saved;
}

}  // namespace mandua
