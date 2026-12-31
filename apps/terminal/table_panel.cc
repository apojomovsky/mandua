#include "terminal/table_panel.h"

#include <algorithm>
#include <utility>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/screen/string.hpp>

#include "mandua/format.h"
#include "mandua/language.h"

#include "terminal/colours.h"

namespace mandua {
namespace {

using ftxui::Event;
using ftxui::Mouse;
using markdown::Side;

constexpr int kNarrowest = 8;
constexpr int kWidest = 28;
// Of everything but the rows below the names.
constexpr int kOtherRows = 13;

// Marks of control would move the cursor of the terminal.
std::string Safe(std::string text) {
  std::replace_if(
      text.begin(), text.end(),
      [](char c) {
        return static_cast<unsigned char>(c) < 0x20U || c == '\x7f';
      },
      ' ');
  return text;
}

}  // namespace

TablePanel::TablePanel(TableForm form)
    : form_(std::move(form)),
      // FTXUI shows no cursor in an empty field, so this takes its place.
      empty_(ftxui::Renderer([] {
        auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
        return ftxui::hbox({cursor, ftxui::filler()});
      })) {
  ftxui::InputOption option;
  option.multiline = false;
  option.cursor_position = &cursor_;
  option.transform = [](ftxui::InputState state) {
    return state.element;
  };
  input_ = ftxui::Input(&text_, option);
  Add(input_);
  Add(empty_);
  Take();
}

ftxui::Component TablePanel::ActiveChild() {
  return button_ || asking_ ? nullptr : text_.empty() ? empty_ : input_;
}

void TablePanel::Take(bool from_start) {
  text_ = Safe(form_.Cell(form_.Current()));
  cursor_ = from_start ? 0 : static_cast<int>(text_.size());
  button_ = false;
}

void TablePanel::Write() {
  // What cannot be shown is kept until the cell is changed.
  if (text_ != Safe(form_.Cell(form_.Current()))) form_.Write(text_);
}

void TablePanel::Paste(const std::string& text) {
  if (button_ || asking_) return;
  const std::string line = Safe(text);
  text_.insert(static_cast<std::size_t>(cursor_), line);
  cursor_ += static_cast<int>(line.size());
  Write();
}

void TablePanel::Letter(char key) {
  using markdown::Format;
  constexpr std::pair<char, Format> formats[] = {{'B', Format::kBold},
                                                 {'I', Format::kItalic},
                                                 {'K', Format::kCode},
                                                 {'W', Format::kLink}};
  for (const auto& [letter, format] : formats) {
    if (letter != key) continue;
    const auto at = static_cast<std::size_t>(cursor_);
    const auto edit = markdown::ApplyFormat(format, text_, at, at);
    if (!edit) return;
    text_.replace(edit->begin, edit->end - edit->begin, edit->text);
    cursor_ = static_cast<int>(edit->selection_begin);
    return Write();
  }
  if (form_.Letter(key)) Take();
}

bool TablePanel::Move(const Event& event) {
  const TableForm::Spot spot = form_.Current();
  const std::string& code = event.input();
  const bool start = cursor_ == 0;
  const bool end = cursor_ == static_cast<int>(text_.size());
  if (code == "\x1b[1;3A" || code == "\x1b[1;3B") {
    form_.MoveRow(code.back() == 'A' ? -1 : 1);
  } else if (code == "\x1b[1;3D" || code == "\x1b[1;3C") {
    form_.MoveColumn(code.back() == 'D' ? -1 : 1);
  } else if (code == "\x1b[1;5H") {
    form_.GoTo({0, 0});
  } else if (code == "\x1b[1;5F") {
    form_.GoTo({form_.Rows() - 1, form_.Columns() - 1});
  } else if (event == Event::ArrowUp) {
    if (spot.row > 0) form_.GoTo({spot.row - 1, spot.column});
  } else if (event == Event::ArrowDown) {
    form_.GoTo({spot.row + 1, spot.column});
  } else if (event == Event::ArrowLeft && start) {
    form_.Back();
  } else if (event == Event::ArrowRight && end) {
    // Only `Tab` adds a row.
    const bool last =
        spot.row + 1 == form_.Rows() && spot.column + 1 == form_.Columns();
    if (last) return true;
    form_.Next();
    Take(/*from_start=*/true);
    return true;
  } else {
    return false;
  }
  Take();
  return true;
}

void TablePanel::Save() {
  saves_ = form_.Changed();
  closed_ = true;
}

void TablePanel::Leave() {
  asking_ = form_.Changed();
  closed_ = !asking_;
}

bool TablePanel::OnEvent(Event event) {
  if (asking_) {
    if (event == Event::Return) {
      Save();
    } else if (event == Event::Character('d')) {
      closed_ = true;
    } else {
      asking_ = false;
    }
    return true;
  }
  if (std::exchange(chord_, false)) {
    const std::string& code = event.input();
    if (event.is_character() && code.size() == 1) {
      const char key = code[0];
      Letter(key >= 'a' && key <= 'z' ? static_cast<char>(key - 'a' + 'A')
                                      : key);
    }
    return true;
  }
  if (event == Event::Escape) {
    Leave();
  } else if (event == Event::CtrlS) {
    Save();
  } else if (event == Event::F6) {
    button_ = !button_;
  } else if (event == Event::CtrlZ || event == Event::CtrlY) {
    if (event == Event::CtrlZ ? form_.Undo() : form_.Redo()) Take();
  } else if (button_) {
    if (event == Event::Return) {
      Save();
    } else if (event == Event::TabReverse || event == Event::ArrowUp) {
      button_ = false;
    }
  } else if (event == Event::CtrlT) {
    chord_ = true;
  } else if (event == Event::Tab || event == Event::TabReverse) {
    event == Event::Tab ? form_.Next() : form_.Back();
    Take();
  } else if (event == Event::Return) {
    if (form_.Below()) {
      Take();
    } else {
      button_ = true;
    }
  } else if (!Move(event)) {
    input_->OnEvent(std::move(event));
    Write();
  }
  return true;
}

void TablePanel::Point(const Mouse& mouse) {
  if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
    if (!asking_) {
      OnEvent(mouse.button == Mouse::WheelUp ? Event::ArrowUp
                                             : Event::ArrowDown);
    }
    return;
  }
  if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
  asking_ = chord_ = false;
  if (save_box_.Contain(mouse.x, mouse.y)) return Save();
  if (close_box_.Contain(mouse.x, mouse.y)) return Leave();
  for (const Drawn& cell : drawn_) {
    if (!cell.box.Contain(mouse.x, mouse.y)) continue;
    if (cell.spot == form_.Current() && !button_) return;
    form_.GoTo(cell.spot);
    return Take();
  }
}

int TablePanel::WidthOf(std::size_t column) const {
  int width = ftxui::string_width(Safe(form_.NameOf(column)));
  for (std::size_t row = 1; row < form_.Rows() && width < kWidest; ++row) {
    // The marks do not show, but do in the field.
    width = std::max(width, static_cast<int>(form_.Cell({row, column}).size()));
  }
  return std::clamp(width, kNarrowest, kWidest);
}

ftxui::Element TablePanel::CellOf(TableForm::Spot spot, int width) const {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  const bool header = spot.row == 0;
  if (header && form_.Cell(spot).empty()) {
    return text(form_.NameOf(spot.column)) | color(Colours().muted) |
           size(WIDTH, EQUAL, width);
  }
  Elements parts;
  int used = 0;
  for (const auto& look : form_.Looks(spot)) {
    std::string shown;
    bool cut = false;
    for (const auto& glyph : Utf8ToGlyphs(Safe(look.text))) {
      const int wide = string_width(glyph);
      cut = used + wide > width;
      if (cut) break;
      shown += glyph;
      used += wide;
    }
    auto part = text(shown) | color(look.code            ? Colours().code
                                    : !look.link.empty() ? Colours().link
                                                         : Colours().text);
    if (header || look.bold) part = part | bold;
    if (look.italic) part = part | italic;
    if (look.strike) part = part | strikethrough;
    parts.push_back(std::move(part));
    if (cut) break;
  }
  const Side side = form_.SideOf(spot.column);
  if (side != Side::kLeft) parts.insert(parts.begin(), filler());
  if (side != Side::kRight) parts.push_back(filler());
  return hbox(std::move(parts)) | size(WIDTH, EQUAL, width);
}

// Moves what is in sight as little as it takes to have the current cell.
void TablePanel::ShowCurrent(const std::vector<int>& widths, int room,
                             int rows) {
  const TableForm::Spot at = form_.Current();
  left_ = std::min({left_, at.column, widths.size() - 1});
  const auto taken = [&] {
    int all = 1;
    for (std::size_t i = left_; i <= at.column; ++i) all += widths[i] + 3;
    return all;
  };
  while (left_ < at.column && taken() > room) ++left_;
  const auto count = static_cast<std::size_t>(rows);
  const std::size_t row = std::max<std::size_t>(at.row, 1);
  if (row < top_) top_ = row;
  if (row >= top_ + count) top_ = row - count + 1;
  // Not past the end after deleting.
  top_ = std::max<std::size_t>(
      std::min(top_, form_.Rows() > count ? form_.Rows() - count : 1), 1);
}

ftxui::Element TablePanel::Draw(int columns, int rows) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  const int room = std::max(columns - 6, kNarrowest + 4);
  std::vector<int> widths;
  for (std::size_t i = 0; i < form_.Columns(); ++i) {
    widths.push_back(WidthOf(i));
  }
  const int below = std::max(rows - kOtherRows, 1);
  ShowCurrent(widths, room, below);
  std::size_t end = left_;
  for (int used = 1; end < widths.size(); ++end) {
    used += widths[end] + 3;
    if (used > room && end > left_) break;
  }
  drawn_.clear();
  const auto rule = [&](const char* start, const char* cross,
                        const char* stop) {
    std::string line = start;
    for (std::size_t i = left_; i < end; ++i) {
      for (int k = 0; k < widths[i] + 2; ++k) line += "─";
      line += i + 1 < end ? cross : stop;
    }
    return text(line) | color(Colours().border);
  };
  const auto bar = [] {
    return text("│") | color(Colours().border);
  };
  const auto line_of = [&](std::size_t row) {
    Elements cells{bar()};
    for (std::size_t i = left_; i < end; ++i) {
      const TableForm::Spot spot{row, i};
      const bool here = spot == form_.Current();
      Element cell;
      if (here && !button_ && !asking_) {
        cell = (text_.empty() ? empty_ : input_)->Render() |
               size(WIDTH, EQUAL, widths[i]);
      } else {
        cell = CellOf(spot, widths[i]);
      }
      cell = hbox({text(" "), std::move(cell), text(" ")});
      if (here)
        cell = std::move(cell) |
               (button_ || asking_ ? Underlaid() : Highlighted());
      drawn_.push_back({spot, {}});
      cells.push_back(std::move(cell) | reflect(drawn_.back().box));
      cells.push_back(bar());
    }
    return hbox(std::move(cells));
  };
  Elements lines{rule("┌", "┬", "┐"), line_of(0), rule("├", "┼", "┤")};
  const std::size_t last =
      std::min(form_.Rows(), top_ + static_cast<std::size_t>(below));
  for (std::size_t row = top_; row < last; ++row) lines.push_back(line_of(row));
  lines.push_back(rule("└", "┴", "┘"));

  std::string more;
  if (left_ > 0) more += "← " + std::to_string(left_) + "  ";
  if (end < widths.size()) {
    more += Tr("{0} more →", widths.size() - end) + "  ";
  }
  Elements all{hbox({text(Tr("Table")) | bold | color(Colours().accent),
                     filler(), text(more) | color(Colours().accent),
                     text(form_.Size()) | color(Colours().muted)}),
               text(""), vbox(std::move(lines))};
  if (form_.HadMore()) {
    all.push_back(paragraph(Tr("Some rows had text beyond the last column. It "
                               "is in new columns.")) |
                  color(Colours().warning));
  }
  all.push_back(text(""));
  if (asking_) {
    all.push_back(text(Tr("Save the changes to the table?")) | bold |
                  focusCursorBlockBlinking);
  } else {
    auto save = text(" " + Tr("Save Table") + " ") | color(Colours().accent);
    if (button_) {
      save = std::move(save) | bold | Highlighted() | focus |
             focusCursorBlockBlinking;
    }
    all.push_back(hbox({std::move(save) | reflect(save_box_), filler(),
                        text(Tr("Cancel")) | reflect(close_box_)}));
  }
  auto box = hbox({text(" "), vbox(std::move(all)), text(" ")}) | border |
             bgcolor(Colours().sidebar) | clear_under;
  return vbox({text(""), hbox({filler(), std::move(box), filler()}), filler()});
}

std::string TablePanel::Keys() const {
  if (asking_) return Tr("⏎ save  d discard  any other key goes back");
  if (chord_) {
    return Tr(
        "r row  c column  d delete row  x delete column  a side  b bold  "
        "i italic  k code  w link");
  }
  return Tr(
      "Tab next  ⏎ below  Alt+arrows move  Ctrl+T more  Ctrl+S save  "
      "Esc close");
}

}  // namespace mandua
