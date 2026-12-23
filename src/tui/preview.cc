#include "tui/preview.h"

#include <string>
#include <utility>

#include <ftxui/screen/color.hpp>

#include "tui/colours.h"

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Elements;
using markdown::Block;
using markdown::Kind;
using markdown::Span;

// Longer words are cut, since only whole pieces wrap.
constexpr std::size_t kLongestPiece = 40;

// The terminal interprets control bytes, so they never reach the screen.
std::string Clean(const std::string& text) {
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

Element Styled(const std::string& text, const Span& span,
               PreviewTargets& targets) {
  auto element = ftxui::text(text);
  if (span.bold) element = element | ftxui::bold;
  if (span.italic) element = element | ftxui::italic;
  if (span.strike) element = element | ftxui::strikethrough;
  if (span.code) element = element | ftxui::color(Colours().code);
  if (!span.link.empty()) {
    element = element | ftxui::underlined | ftxui::color(Colours().accent);
    if (span.link.starts_with("https://") || span.link.starts_with("http://")) {
      element = ftxui::hyperlink(Clean(span.link), element);
    }
    if (span.wiki) {
      targets.links.push_back({{0, -1, 0, -1}, span.link});
      element = element | ftxui::reflect(targets.links.back().box);
    }
  }
  return element;
}

// Spans joined into words, which wrap without splitting across styles.
Element Flow(const std::vector<Span>& spans, PreviewTargets& targets) {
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
    const std::string text =
        Clean(span.image.empty() ? span.text : "[image: " + span.text + "]");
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
      word.push_back(Styled(text.substr(start, i + 1 - start), span, targets));
      if (space || length >= kLongestPiece) end_word();
      start = i + 1;
      length = 0;
    }
  }
  end_line();
  return ftxui::vbox(std::move(lines));
}

Elements Lay(const std::vector<Block>& blocks, bool spaced,
             PreviewTargets& targets);

Element Body(const Block& block, PreviewTargets& targets) {
  Elements parts;
  if (!block.spans.empty()) parts.push_back(Flow(block.spans, targets));
  for (auto& child : Lay(block.children, /*spaced=*/false, targets)) {
    parts.push_back(std::move(child));
  }
  return ftxui::vbox(std::move(parts));
}

Element List(const Block& list, PreviewTargets& targets) {
  Elements rows;
  int number = list.level;
  for (const Block& item : list.children) {
    std::string marker = list.ordered ? std::to_string(number++) + "." : "•";
    if (item.task) marker = *item.task ? "☑" : "☐";
    auto mark =
        ftxui::text(" " + marker + " ") | ftxui::color(Colours().accent);
    if (item.task) {
      targets.tasks.push_back({0, -1, 0, -1});
      mark = mark | ftxui::reflect(targets.tasks.back());
    }
    rows.push_back(
        ftxui::hbox({std::move(mark), Body(item, targets) | ftxui::flex}));
  }
  return ftxui::vbox(std::move(rows));
}

Element Code(const Block& block) {
  std::string source;
  for (const Span& span : block.spans) source += span.text;
  Elements lines;
  for (std::size_t start = 0; start <= source.size();) {
    const auto end = std::min(source.find('\n', start), source.size());
    lines.push_back(
        ftxui::text("  " + Clean(source.substr(start, end - start))) |
        ftxui::color(Colours().code));
    start = end + 1;
  }
  return ftxui::vbox(std::move(lines));
}

Element Table(const Block& table) {
  std::vector<Elements> grid;
  for (const Block& row : table.children) {
    Elements cells;
    for (const Block& cell : row.children) {
      std::string content;
      for (const Span& span : cell.spans) content += span.text;
      auto element = ftxui::text(" " + Clean(content) + "  ");
      if (row.header) element = element | ftxui::bold | ftxui::underlined;
      cells.push_back(std::move(element));
    }
    grid.push_back(std::move(cells));
  }
  return ftxui::hbox({ftxui::gridbox(std::move(grid)), ftxui::filler()});
}

Element One(const Block& block, PreviewTargets& targets) {
  switch (block.kind) {
    case Kind::kHeading: {
      auto heading = Flow(block.spans, targets) | ftxui::bold;
      return block.level <= 2 ? heading | ftxui::color(Colours().accent)
                              : heading;
    }
    case Kind::kCode:
      return Code(block);
    case Kind::kQuote:
      return ftxui::hbox(
          {ftxui::separatorHeavy() | ftxui::color(Colours().accent),
           ftxui::text(" "),
           Body(block, targets) | ftxui::color(Colours().muted) | ftxui::flex});
    case Kind::kList:
      return List(block, targets);
    case Kind::kRule:
      return ftxui::separator() | ftxui::color(Colours().muted);
    case Kind::kTable:
      return Table(block);
    default:
      return Body(block, targets);
  }
}

Elements Lay(const std::vector<Block>& blocks, bool spaced,
             PreviewTargets& targets) {
  Elements out;
  for (const Block& block : blocks) {
    if (spaced && !out.empty()) out.push_back(ftxui::text(""));
    out.push_back(One(block, targets));
  }
  return out;
}

}  // namespace

ftxui::Element RenderMarkdown(const std::vector<Block>& blocks,
                              PreviewTargets& targets) {
  targets = {};
  return ftxui::vbox(Lay(blocks, /*spaced=*/true, targets));
}

}  // namespace mandua
