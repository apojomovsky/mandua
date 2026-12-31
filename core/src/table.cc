#include "mandua/table.h"

#include <algorithm>
#include <utility>

namespace mandua::markdown {
namespace {

// Text without a place to break it, which may change its look inside.
struct Word {
  struct Piece {
    std::string_view text;
    const Span* look;
  };
  std::vector<Piece> pieces;
  double width = 0;
  // Blanks before it, which are not shown where a line begins.
  Piece gap = {};
  double gap_width = 0;
  // Whether it begins a line that the note asks for.
  bool breaks = false;
};

// Gives each what it wants, or the same as the others that want too much.
std::vector<double> Share(const std::vector<double>& wanted, double left) {
  std::vector<std::size_t> order(wanted.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    return wanted[a] < wanted[b];
  });
  std::vector<double> given(wanted.size());
  for (std::size_t i = 0; i < order.size(); ++i) {
    given[order[i]] = std::min(wanted[order[i]],
                               left / static_cast<double>(order.size() - i));
    left -= given[order[i]];
  }
  return given;
}

double Sum(const std::vector<double>& all) {
  double sum = 0;
  for (const double one : all) sum += one;
  return sum;
}

std::vector<Word> WordsOf(const Block& cell, bool header,
                          const MeasureText& measure) {
  std::vector<Word> words;
  // Whether the next text goes on with the last word.
  bool open = false;
  Word next;
  for (const Span& span : cell.spans) {
    if (span.line_break) {
      open = false;
      next = {};
      next.breaks = true;
      continue;
    }
    const std::string_view text = span.text;
    for (std::size_t at = 0; at < text.size();) {
      const bool blank = text[at] == ' ';
      const auto stop =
          std::min(blank ? text.find_first_not_of(' ', at) : text.find(' ', at),
                   text.size());
      const Word::Piece piece{text.substr(at, stop - at), &span};
      const double width = measure(piece.text, span, header);
      if (blank) {
        open = false;
        next.gap = piece;
        next.gap_width = width;
      } else {
        if (!open) words.push_back(std::exchange(next, {}));
        open = true;
        words.back().pieces.push_back(piece);
        words.back().width += width;
      }
      at = stop;
    }
  }
  return words;
}

// Fills the lines of a cell.
class Filler {
 public:
  Filler(std::size_t column, double width, bool header,
         const MeasureText& measure, TableRow& row)
      : column_(column),
        width_(width),
        header_(header),
        measure_(measure),
        row_(row),
        first_(row.parts.size()) {}

  void Add(const Word& word) {
    // Sums of widths are not exact.
    constexpr double slack = 0.01;
    if (word.breaks ||
        (x_ > 0 && x_ + word.gap_width + word.width > width_ + slack)) {
      End();
    }
    if (x_ > 0 && word.gap.look != nullptr) {
      Put(word.gap.text, *word.gap.look, word.gap_width);
    }
    for (const auto& piece : word.pieces) {
      const double whole = measure_(piece.text, *piece.look, header_);
      if (x_ + whole <= width_ + slack) {
        Put(piece.text, *piece.look, whole);
        continue;
      }
      // Not even alone on a line: letter by letter.
      for (std::size_t at = 0; at < piece.text.size();) {
        std::size_t end = at + 1;
        while (end < piece.text.size() &&
               (static_cast<unsigned char>(piece.text[end]) & 0xC0) == 0x80) {
          ++end;
        }
        const auto letter = piece.text.substr(at, end - at);
        const double width = measure_(letter, *piece.look, header_);
        if (x_ > 0 && x_ + width > width_ + slack) End();
        Put(letter, *piece.look, width);
        at = end;
      }
    }
  }

  // Moves the lines to their side.
  void Finish(Side side) {
    End();
    row_.lines = std::max(row_.lines, std::max<std::size_t>(line_, 1));
    if (side == Side::kLeft) return;
    for (std::size_t i = first_; i < row_.parts.size(); ++i) {
      const double free = std::max(width_ - widths_[row_.parts[i].line], 0.0);
      row_.parts[i].x += side == Side::kRight ? free : free / 2;
    }
  }

 private:
  void Put(std::string_view text, const Span& look, double width) {
    if (!row_.parts.empty() && row_.parts.size() > first_ &&
        row_.parts.back().line == line_ && row_.parts.back().look == &look) {
      row_.parts.back().text += text;
    } else {
      row_.parts.push_back({column_, line_, x_, std::string(text), &look});
    }
    x_ += width;
  }

  void End() {
    widths_.push_back(x_);
    x_ = 0;
    ++line_;
  }

  const std::size_t column_;
  const double width_;
  const bool header_;
  const MeasureText& measure_;
  TableRow& row_;
  const std::size_t first_;
  std::vector<double> widths_;
  std::size_t line_ = 0;
  double x_ = 0;
};

std::size_t SkipBlanks(std::string_view line, std::size_t at) {
  return std::min(line.find_first_not_of(" \t", at), line.size());
}

// Where code that begins at a place ends, or the end of its marks.
std::size_t SkipCode(std::string_view line, std::size_t at) {
  const auto begin = std::min(line.find_first_not_of('`', at), line.size());
  for (auto next = begin; (next = line.find('`', next)) < line.size();) {
    const auto end = std::min(line.find_first_not_of('`', next), line.size());
    if (end - next == begin - at) return end;
    next = end;
  }
  return begin;
}

// Takes text up to the end of its line, and where the line begins.
void PlaceRow(Block& row, std::string_view text, std::size_t at) {
  const auto cells = CellsIn(text, at);
  for (std::size_t i = 0; i < row.children.size(); ++i) {
    std::size_t begin = text.size();
    if (i < cells.size()) {
      const auto [first, end] = cells[i];
      begin = SkipBlanks(text, first);
      // In the middle of the blanks of an empty one, if there are several.
      if (begin >= end) begin = end > first + 1 ? end - 1 : end;
    }
    row.children[i].begin = begin;
  }
}

void FindTables(const std::vector<Block>& blocks,
                std::vector<const Block*>& found) {
  for (const Block& block : blocks) {
    if (block.kind == Kind::kTable) {
      found.push_back(&block);
    } else if (block.kind != Kind::kQuote) {
      FindTables(block.children, found);
    }
  }
}

}  // namespace

// The header may be on the line where an item of a list begins.
std::size_t SkipMarkers(std::string_view line, std::size_t at) {
  while (true) {
    at = SkipBlanks(line, at);
    auto end = std::min(line.find_first_not_of("0123456789", at), line.size());
    if (end < line.size() && end - at < 10 &&
        (end > at ? line[end] == '.' || line[end] == ')'
                  : line[end] == '-' || line[end] == '*' || line[end] == '+')) {
      ++end;
      if (end < line.size() && (line[end] == ' ' || line[end] == '\t')) {
        at = end;
        continue;
      }
    }
    return at;
  }
}

std::vector<mandua::Span> CellsIn(std::string_view line, std::size_t at) {
  std::vector<mandua::Span> cells;
  at = SkipBlanks(line, at);
  if (at < line.size() && line[at] == '|') ++at;
  while (SkipBlanks(line, at) < line.size()) {
    const std::size_t begin = at;
    while (at < line.size() && line[at] != '|') {
      at = line[at] == '`'    ? SkipCode(line, at)
           : line[at] == '\\' ? at + 2
                              : at + 1;
    }
    at = std::min(at, line.size());
    cells.push_back({begin, at});
    if (at < line.size()) ++at;
  }
  return cells;
}

std::vector<double> ShareColumns(const std::vector<double>& least,
                                 const std::vector<double>& most, double room) {
  if (Sum(most) <= room) return most;
  const double needed = Sum(least);
  // Not even the longest words fit.
  if (needed > room) return Share(least, room);
  std::vector<double> more(least.size());
  for (std::size_t i = 0; i < more.size(); ++i) more[i] = most[i] - least[i];
  more = Share(more, room - needed);
  for (std::size_t i = 0; i < more.size(); ++i) more[i] += least[i];
  return more;
}

TableLayout LayOutTable(const Block& table, const TableRoom& room,
                        const MeasureText& measure) {
  TableLayout layout;
  // The header says how many there are.
  const std::size_t count =
      table.children.empty() ? 0 : table.children[0].children.size();
  if (count == 0) return layout;
  std::vector<double> least(count, 0);
  std::vector<double> most(count, 0);
  std::vector<std::vector<std::vector<Word>>> cells;
  for (const Block& row : table.children) {
    auto& words = cells.emplace_back();
    for (std::size_t i = 0; i < std::min(count, row.children.size()); ++i) {
      words.push_back(WordsOf(row.children[i], row.header, measure));
      double line = 0;
      for (const Word& word : words.back()) {
        least[i] = std::max(least[i], word.width);
        const bool starts = line == 0 || word.breaks;
        line = (starts ? 0 : line + word.gap_width) + word.width;
        most[i] = std::max(most[i], line);
      }
    }
  }
  if (room.word > 0) {
    for (double& one : least) one = std::min(one, room.word);
  }
  if (room.width <= 0) {
    layout.columns = most;
  } else {
    const double wide = room.word > 0 ? std::max(room.width, Sum(least)) : 0;
    layout.columns = ShareColumns(least, most, std::max(room.width, wide));
  }
  for (std::size_t r = 0; r < cells.size(); ++r) {
    TableRow& row = layout.rows.emplace_back();
    row.header = table.children[r].header;
    for (std::size_t i = 0; i < cells[r].size(); ++i) {
      Filler filler(i, layout.columns[i], row.header, measure, row);
      for (const Word& word : cells[r][i]) filler.Add(word);
      filler.Finish(table.children[r].children[i].side);
    }
  }
  return layout;
}

void PlaceCells(Block& table, std::string_view source) {
  std::size_t begin = 0;
  for (std::size_t i = 0; i < table.children.size(); ++i) {
    const auto stop = std::min(source.find('\n', begin), source.size());
    const bool carriage = stop > begin && source[stop - 1] == '\r';
    const auto end = carriage ? stop - 1 : stop;
    PlaceRow(table.children[i], source.substr(0, end),
             i == 0 ? SkipMarkers(source.substr(0, end), begin) : begin);
    begin = std::min(stop + 1, source.size());
    // The second line has the dashes.
    if (i == 0) {
      begin = std::min(source.find('\n', begin), source.size() - 1) + 1;
    }
  }
}

std::vector<const Block*> TablesIn(const std::vector<Block>& blocks) {
  std::vector<const Block*> found;
  FindTables(blocks, found);
  return found;
}

}  // namespace mandua::markdown
