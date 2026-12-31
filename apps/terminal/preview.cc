#include "terminal/preview.h"

#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include <ftxui/screen/color.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/util/autoreset.hpp>

#include "mandua/language.h"

#include "terminal/colours.h"

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Elements;
using markdown::Block;
using markdown::Kind;
using markdown::Span;

// Longer words are cut, since only whole pieces wrap.
constexpr std::size_t kLongestPiece = 40;

// Shows a part of something larger than its place.
class Shifted : public ftxui::Node {
 public:
  Shifted(Element content, int x, int y)
      : ftxui::Node({std::move(content)}), x_(x), y_(y) {}

  void SetBox(ftxui::Box box) override {
    ftxui::Node::SetBox(box);
    const auto& needed = children_[0]->requirement();
    children_[0]->SetBox(
        {box.x_min - x_, std::max(box.x_max, box.x_min - x_ + needed.min_x),
         box.y_min - y_, std::max(box.y_max, box.y_min - y_ + needed.min_y)});
  }

  void Render(ftxui::Screen& screen) override {
    const ftxui::AutoReset<ftxui::Box> stencil(
        &screen.stencil, ftxui::Box::Intersection(box_, screen.stencil));
    children_[0]->Render(screen);
  }

 private:
  int x_;
  int y_;
};

// What is being laid out.
struct Page {
  PreviewTargets& targets;
  Diagrams& diagrams;
  int columns;
  std::size_t diagrams_seen = 0;
  std::size_t tables_seen = 0;
};

// Leaves less room for what is inside something, while it lives.
class Indented {
 public:
  Indented(Page& page, int columns) : page_(page), columns_(columns) {
    page_.columns -= columns_;
  }
  ~Indented() { page_.columns += columns_; }
  Indented(const Indented&) = delete;
  Indented& operator=(const Indented&) = delete;

 private:
  Page& page_;
  int columns_;
};

Element Styled(const std::string& text, const Span& span,
               PreviewTargets& targets) {
  auto element = ftxui::text(text);
  if (span.bold) element = element | ftxui::bold;
  if (span.italic) element = element | ftxui::italic;
  if (span.strike) element = element | ftxui::strikethrough;
  if (span.done) element = element | ftxui::color(Colours().muted);
  if (span.code) element = element | ftxui::color(Colours().code);
  if (!span.link.empty()) {
    element = element | ftxui::underlined |
              ftxui::color(span.missing ? Colours().muted : Colours().link);
    if (span.link.starts_with("https://") || span.link.starts_with("http://")) {
      element = ftxui::hyperlink(PrintableLine(span.link), element);
    }
    if (span.wiki) {
      targets.links.push_back({{0, -1, 0, -1}, span.link});
      element = element | ftxui::reflect(targets.links.back().box);
    }
  }
  return element;
}

// Spans joined into words, which wrap without splitting across styles.
Element Flow(const std::vector<Span>& spans, Page& page) {
  Elements lines;
  Elements words;
  Elements word;
  const auto end_word = [&] {
    if (!word.empty()) words.push_back(ftxui::hbox(std::move(word)));
    word.clear();
  };
  const auto end_line = [&] {
    end_word();
    lines.push_back(ftxui::hflow(std::move(words)));
    words.clear();
  };
  for (const Span& span : spans) {
    if (span.line_break) {
      end_line();
      continue;
    }
    const std::string text = PrintableLine(
        span.image.empty()
            ? span.text
            : "[image: " + (span.text.empty() ? span.image : span.text) + "]");
    std::size_t start = 0;
    std::size_t length = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
      ++length;
      const bool space = text[i] == ' ';
      // Never cut inside a UTF-8 sequence.
      const bool boundary =
          i + 1 == text.size() ||
          (static_cast<unsigned char>(text[i + 1]) & 0xC0) != 0x80;
      if (!space && !(length >= kLongestPiece && boundary) &&
          i + 1 != text.size()) {
        continue;
      }
      word.push_back(
          Styled(text.substr(start, i + 1 - start), span, page.targets));
      if (space || length >= kLongestPiece) end_word();
      start = i + 1;
      length = 0;
    }
  }
  end_line();
  return ftxui::vbox(std::move(lines));
}

Elements Lay(const std::vector<Block>& blocks, bool spaced, Page& page);

Element Body(const Block& block, Page& page) {
  Elements parts;
  if (!block.spans.empty()) parts.push_back(Flow(block.spans, page));
  for (auto& child : Lay(block.children, /*spaced=*/false, page)) {
    parts.push_back(std::move(child));
  }
  return ftxui::vbox(std::move(parts));
}

Element List(const Block& list, Page& page) {
  const Indented indented(page, 4);
  Elements rows;
  int number = list.level;
  for (const Block& item : list.children) {
    std::string marker = list.ordered ? std::to_string(number++) + "." : "•";
    if (item.task) marker = *item.task ? "☑" : "☐";
    auto mark = ftxui::text(marker + " ") | ftxui::color(Colours().accent);
    if (item.task) {
      page.targets.tasks.push_back({0, -1, 0, -1});
      mark = mark | ftxui::reflect(page.targets.tasks.back());
    }
    rows.push_back(
        ftxui::hbox({std::move(mark), Body(item, page) | ftxui::flex}));
  }
  return ftxui::vbox(std::move(rows));
}

Element Code(const Block& block) {
  Elements lines;
  Elements line = {ftxui::text("  ")};
  for (const Span& span : block.spans) {
    const std::string_view text = span.text;
    for (std::size_t start = 0; start <= text.size();) {
      const auto end = std::min(text.find('\n', start), text.size());
      line.push_back(ftxui::text(PrintableLine(
                         std::string(text.substr(start, end - start)))) |
                     ftxui::color(Colours().Of(span.ink)));
      if (end < text.size()) {
        lines.push_back(ftxui::hbox(std::move(line)));
        line = {ftxui::text("  ")};
      }
      start = end + 1;
    }
  }
  lines.push_back(ftxui::hbox(std::move(line)));
  return ftxui::vbox(std::move(lines));
}

Element Note(const std::string& text) {
  return ftxui::text("  " + text) | ftxui::color(Colours().muted);
}

Element Diagram(const Block& block, Page& page) {
  const std::size_t index = page.diagrams_seen++;
  const auto drawing = page.diagrams.Text(CodeOf(block), page.columns);
  if (!drawing->problem.empty()) {
    return ftxui::vbox({Code(block), Note(drawing->problem)});
  }
  page.targets.diagrams.push_back({{0, -1, 0, -1}, index});
  auto lines = DiagramLines(drawing->content) |
               ftxui::reflect(page.targets.diagrams.back().box);
  if (drawing->columns <= page.columns) return lines;
  return ftxui::vbox(
      {Note(Tr("Wider than this window: z shows it whole")), std::move(lines)});
}

Element Rows(const TableText& text, PreviewTargets& targets) {
  Elements lines;
  for (const auto& line : text.lines) {
    Elements runs;
    for (const auto& run : line.runs) {
      if (run.look == nullptr) {
        runs.push_back(ftxui::text(run.text) | ftxui::color(Colours().muted));
      } else {
        auto element = Styled(run.text, *run.look, targets);
        runs.push_back(run.header ? element | ftxui::bold : element);
      }
    }
    lines.push_back(ftxui::hbox(std::move(runs)));
  }
  return ftxui::vbox(std::move(lines));
}

Element Table(const Block& table, Page& page) {
  const std::size_t index = page.tables_seen++;
  const auto text = DrawTable(table, page.columns);
  auto lines = Rows(text, page.targets);
  if (text.columns <= page.columns) {
    return ftxui::hbox({std::move(lines), ftxui::filler()});
  }
  page.targets.tables.push_back({{0, -1, 0, -1}, index});
  return ftxui::vbox({Note(Tr("Wider than this window: z shows it whole")),
                      std::make_shared<Shifted>(std::move(lines), 0, 0) |
                          ftxui::reflect(page.targets.tables.back().box)});
}

Element One(const Block& block, Page& page) {
  switch (block.kind) {
    case Kind::kHeading: {
      auto heading = Flow(block.spans, page) | ftxui::bold;
      return block.level <= 2 ? heading | ftxui::color(Colours().accent)
                              : heading;
    }
    case Kind::kCode:
      return IsDiagram(block) ? Diagram(block, page) : Code(block);
    case Kind::kQuote: {
      const Indented indented(page, 2);
      return ftxui::hbox(
          {ftxui::separatorHeavy() | ftxui::color(Colours().accent),
           ftxui::text(" "),
           Body(block, page) | ftxui::color(Colours().muted) | ftxui::flex});
    }
    case Kind::kList:
      return List(block, page);
    case Kind::kRule:
      return ftxui::separator() | ftxui::color(Colours().muted);
    case Kind::kTable:
      return Table(block, page);
    default:
      return Body(block, page);
  }
}

void Collect(const std::vector<Block>& blocks, int columns,
             std::optional<std::size_t> wanted, std::size_t& diagrams,
             std::size_t& tables, std::vector<WholeFigure>& found) {
  for (const Block& block : blocks) {
    if (markdown::IsDiagram(block)) {
      found.push_back({diagrams++, CodeOf(block), std::nullopt});
    } else if (block.kind == Kind::kTable) {
      const std::size_t index = tables++;
      if (index == wanted || DrawTable(block, columns).columns > columns) {
        found.push_back({index, "", block});
      }
    } else {
      Collect(block.children, columns, wanted, diagrams, tables, found);
    }
  }
}

Elements Lay(const std::vector<Block>& blocks, bool spaced, Page& page) {
  Elements out;
  for (const Block& block : blocks) {
    if (spaced && !out.empty()) out.push_back(ftxui::text(""));
    out.push_back(One(block, page));
  }
  return out;
}

}  // namespace

std::string PrintableLine(const std::string& text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto c = static_cast<unsigned char>(text[i]);
    if (c == '\t') {
      out += "    ";
    } else if (c < 0x20 || c == 0x7f) {
      out += ' ';
    } else if (c == 0xC2 && i + 1 < text.size() &&
               static_cast<unsigned char>(text[i + 1]) < 0xA0) {
      // C1 controls, encoded as UTF-8.
      out += ' ';
      ++i;
    } else {
      out += text[i];
    }
  }
  return out;
}

std::vector<WholeFigure> FiguresIn(const std::vector<Block>& blocks,
                                   int columns,
                                   std::optional<std::size_t> wanted) {
  std::vector<WholeFigure> found;
  std::size_t diagrams = 0;
  std::size_t tables = 0;
  Collect(blocks, columns, wanted, diagrams, tables, found);
  return found;
}

ftxui::Element TableLines(const TableText& text, int x, int y) {
  // Nothing in it can be clicked.
  PreviewTargets none;
  auto lines = Rows(text, none);
  return std::make_shared<Shifted>(std::move(lines), x, y);
}

// U+2500 to U+25FF.
bool IsDiagramLine(std::string_view character) {
  return character.size() == 3 && character[0] == '\xE2' &&
         character[1] >= '\x94' && character[1] <= '\x97';
}

ftxui::Element DiagramLines(const std::string& drawing, int x, int y) {
  Elements lines;
  std::istringstream input(drawing);
  for (std::string line; std::getline(input, line);) {
    line = PrintableLine(line);
    Elements parts;
    // Runs of lines and arrows, and of the text between them.
    std::size_t start = 0;
    bool drawn = false;
    const auto end_run = [&](std::size_t end) {
      if (end == start) return;
      auto run = ftxui::text(line.substr(start, end - start));
      parts.push_back(drawn ? run | ftxui::color(Colours().accent) : run);
      start = end;
    };
    for (std::size_t i = 0; i < line.size();) {
      std::size_t next = i + 1;
      while (next < line.size() &&
             (static_cast<unsigned char>(line[next]) & 0xC0) == 0x80) {
        ++next;
      }
      if (line[i] != ' ' &&
          IsDiagramLine(std::string_view(line).substr(i, next - i)) != drawn) {
        end_run(i);
        drawn = !drawn;
      }
      i = next;
    }
    end_run(line.size());
    lines.push_back(ftxui::hbox(std::move(parts)));
  }
  return std::make_shared<Shifted>(ftxui::vbox(std::move(lines)), x, y);
}

ftxui::Element RenderMarkdown(const std::vector<Block>& blocks,
                              PreviewTargets& targets, Diagrams& diagrams,
                              int columns) {
  targets = {};
  Page page{targets, diagrams, std::max(columns, 1)};
  return ftxui::vbox(Lay(blocks, /*spaced=*/true, page));
}

}  // namespace mandua
