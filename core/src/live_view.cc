#include "mandua/live_view.h"

#include <md4c.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "mandua/language.h"
#include "mandua/markdown.h"
#include "mandua/table.h"
#include "mandua/tasks.h"
#include "mandua/text.h"
#include "mandua/wiki_links.h"

namespace mandua::markdown {
namespace {

constexpr std::string_view kBlank = " \t\r";

struct Styler {
  std::string_view source;
  LiveView view;
  // Whether the parser reported a byte as text, and as the text of an image.
  std::vector<bool> text;
  std::vector<bool> image;
  ByteStyle style{.look = Look::kText};
  int bold = 0;
  int italic = 0;
  int strike = 0;
  int quote = 0;
  int code = 0;
  int images = 0;
  int table = 0;
  int heading = 0;
  std::vector<bool> done;
  // Extent of the text of the current code block.
  std::size_t block_begin = std::string_view::npos;
  std::size_t block_end = 0;
  // Whether it is a diagram, and its text.
  bool diagram = false;
  std::string block;
  std::string language;
  // Where the text of the block is in the source: its place in `block`, the one
  // in the source and its size. Indentation and line ends are not in both.
  struct Part {
    std::size_t at;
    std::size_t begin;
    std::size_t size;
  };
  std::vector<Part> parts;
  // Lines of the current table before its first text, and its rows so far.
  std::size_t table_begin = std::string_view::npos;
  std::size_t row = 0;
  // Tables outside of quotes, and those of them that can be drawn.
  std::size_t tables = 0;
  std::vector<std::size_t> drawn;

  // Whether this is the text of a task that is done. Those inside it are apart.
  [[nodiscard]] bool Finished() const {
    return !done.empty() && done.back() && table == 0 &&
           style.look != Look::kCodeBlock;
  }

  [[nodiscard]] Look Current() const {
    if (style.look == Look::kCodeBlock || table > 0) {
      return table > 0 ? Look::kTable : Look::kCodeBlock;
    }
    if (code > 0) return Look::kCode;
    if (heading > 0) {
      return heading == 1   ? Look::kHeading1
             : heading == 2 ? Look::kHeading2
                            : Look::kHeading3;
    }
    return quote > 0 || strike > 0 || Finished() ? Look::kMuted : Look::kText;
  }

  void Add(std::size_t begin, std::size_t size) {
    ByteStyle current = style;
    current.look = Current();
    current.bold = bold > 0;
    current.italic = italic > 0;
    current.strike = strike > 0 || Finished();
    for (std::size_t i = begin; i < begin + size; ++i) {
      view.bytes[i] = current;
      text[i] = true;
      image[i] = images > 0;
    }
    if (table > 0 && table_begin == std::string_view::npos) FindTable(begin);
    if (style.look == Look::kCodeBlock) {
      parts.push_back({block.size() - size, begin, size});
      block_begin = std::min(block_begin, begin);
      block_end = std::max(block_end, begin + size);
    }
  }

  // Finds where the table begins from the first text that it has.
  void FindTable(std::size_t at) {
    const auto start = [&](std::size_t place) {
      const auto stop =
          place == 0 ? std::string_view::npos : source.rfind('\n', place - 1);
      return stop == std::string_view::npos ? 0 : stop + 1;
    };
    table_begin = start(at);
    // The dashes go between the header and the others.
    for (std::size_t above = row > 1 ? row : 0; above > 0; --above) {
      if (table_begin == 0) return;
      table_begin = start(table_begin - 1);
    }
  }

  // Line ends and blank lines of a code block share its background.
  void FillBlock() {
    if (block_begin == std::string_view::npos) return;
    const auto stop = source.find('\n', block_end == 0 ? 0 : block_end - 1);
    const auto end = stop == std::string_view::npos ? source.size() : stop + 1;
    for (std::size_t i = block_begin; i < end; ++i) {
      if (!text[i]) view.bytes[i].look = Look::kCodeBlock;
    }
  }

  // Tells the pieces of a program apart.
  void ColourBlock() {
    auto part = parts.begin();
    for (const auto& run : ColourCode(language, block)) {
      while (part != parts.end() && part->at + part->size <= run.begin) ++part;
      for (auto each = part; each != parts.end() && each->at < run.end;
           ++each) {
        const auto from = std::max(run.begin, each->at) - each->at;
        const auto to = std::min(run.end - each->at, each->size);
        for (auto i = from; i < to; ++i) {
          view.bytes[each->begin + i].ink = run.ink;
        }
      }
    }
  }

  void AddDates();
  void AddDiagram();
  void AddTable();
  void ReadTables();
  void AddImage(std::size_t begin, std::size_t end);
  void Line(std::size_t begin, std::size_t end);
  std::size_t Prefix(std::size_t begin, std::size_t end);
  void Gap(std::size_t begin, std::size_t end);
};

int EnterBlock(MD_BLOCKTYPE type, void* detail, void* data) {
  auto& styler = *static_cast<Styler*>(data);
  if (type == MD_BLOCK_QUOTE) ++styler.quote;
  if (type == MD_BLOCK_TABLE) {
    ++styler.table;
    styler.table_begin = std::string_view::npos;
    styler.row = 0;
  }
  if (type == MD_BLOCK_TR) ++styler.row;
  if (type == MD_BLOCK_H) {
    styler.heading =
        static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level);
  }
  if (type == MD_BLOCK_LI) {
    const auto& item = *static_cast<MD_BLOCK_LI_DETAIL*>(detail);
    styler.done.push_back(item.is_task && item.task_mark != ' ');
  }
  if (type == MD_BLOCK_CODE) {
    styler.style.look = Look::kCodeBlock;
    styler.block_begin = std::string_view::npos;
    styler.block_end = 0;
    const auto& language = static_cast<MD_BLOCK_CODE_DETAIL*>(detail)->lang;
    styler.block.clear();
    styler.parts.clear();
    styler.language =
        language.text == nullptr
            ? std::string()
            : FoldCase(std::string_view(language.text, language.size));
    styler.diagram = styler.quote == 0 && styler.language == "mermaid";
  }
  return 0;
}

int LeaveBlock(MD_BLOCKTYPE type, void*, void* data) {
  auto& styler = *static_cast<Styler*>(data);
  if (type == MD_BLOCK_QUOTE) --styler.quote;
  if (type == MD_BLOCK_TABLE) {
    --styler.table;
    if (styler.quote == 0) styler.AddTable();
  }
  if (type == MD_BLOCK_H) styler.heading = 0;
  if (type == MD_BLOCK_LI) styler.done.pop_back();
  if (type == MD_BLOCK_CODE) {
    styler.FillBlock();
    styler.ColourBlock();
    if (styler.diagram) styler.AddDiagram();
    styler.style.look = Look::kText;
  }
  return 0;
}

int Span(Styler& styler, MD_SPANTYPE type, int change) {
  if (type == MD_SPAN_STRONG) styler.bold += change;
  if (type == MD_SPAN_EM) styler.italic += change;
  if (type == MD_SPAN_DEL) styler.strike += change;
  if (type == MD_SPAN_CODE) styler.code += change;
  if (type == MD_SPAN_IMG) styler.images += change;
  if (type == MD_SPAN_A || type == MD_SPAN_WIKILINK) {
    styler.style.link = change > 0;
  }
  return 0;
}

int EnterSpan(MD_SPANTYPE type, void*, void* data) {
  return Span(*static_cast<Styler*>(data), type, 1);
}

int LeaveSpan(MD_SPANTYPE type, void*, void* data) {
  return Span(*static_cast<Styler*>(data), type, -1);
}

int Text(MD_TEXTTYPE, const MD_CHAR* text, MD_SIZE size, void* data) {
  auto& styler = *static_cast<Styler*>(data);
  if (styler.style.look == Look::kCodeBlock) styler.block.append(text, size);
  // Some text, such as line breaks, is not part of the source.
  const std::less<const char*> before;
  const char* first = styler.source.data();
  if (before(text, first) || !before(text, first + styler.source.size())) {
    return 0;
  }
  styler.Add(static_cast<std::size_t>(text - first), size);
  return 0;
}

std::string_view Trimmed(std::string_view line) {
  const auto start = line.find_first_not_of(kBlank);
  if (start == std::string_view::npos) return {};
  return line.substr(start, line.find_last_not_of(kBlank) - start + 1);
}

// How many symbols of a fence a line starts with.
std::size_t FenceOf(std::string_view line) {
  if (line.empty() || (line.front() != '`' && line.front() != '~')) return 0;
  const auto size = std::min(line.find_first_not_of(line.front()), line.size());
  return size < 3 ? 0 : size;
}

// Adds the current code block if both of its fences are there.
void Styler::AddDiagram() {
  if (block_begin == std::string_view::npos) return;
  if (block.ends_with('\n')) block.pop_back();
  std::size_t begin = block_begin;
  std::string_view first;
  do {
    if (begin == 0) return;
    const auto stop =
        begin == block_begin ? source.rfind('\n', begin - 1) : begin - 1;
    if (stop == std::string_view::npos) return;
    const auto before =
        stop == 0 ? std::string_view::npos : source.rfind('\n', stop - 1);
    begin = before == std::string_view::npos ? 0 : before + 1;
    first = Trimmed(source.substr(begin, stop - begin));
    // The first line of a list item has its marker before the fence.
    first = first.substr(std::min(first.find_first_of("`~"), first.size()));
  } while (FenceOf(first) == 0);
  const std::size_t size = FenceOf(first);
  for (std::size_t at = block_end == 0 ? 0 : block_end - 1;;) {
    const auto next = source.find('\n', at);
    if (next == std::string_view::npos) return;
    at = next + 1;
    const auto end = std::min(source.find('\n', at), source.size());
    const auto line = Trimmed(source.substr(at, end - at));
    if (line.empty()) continue;
    // The end of the note or of the list closes a block too.
    if (line.front() != first.front() || FenceOf(line) < size) return;
    const bool carriage = end > at && source[end - 1] == '\r';
    view.insets.push_back({Inset::Kind::kDiagram, begin,
                           carriage ? end - 1 : end, std::move(block)});
    return;
  }
}

void Styler::AddDates() {
  if (source.find("due:") == std::string_view::npos) return;
  for (const Glyph& glyph : view.glyphs) {
    if (glyph.kind != Glyph::Kind::kTask) continue;
    const auto stop = std::min(source.find('\n', glyph.end), source.size());
    const auto begin = std::min(glyph.end + 1, stop);
    const auto words = FindDue(TaskText(source, view, begin, stop));
    if (!words) continue;
    view.dates.push_back({begin + words->begin, begin + words->end, words->due,
                          glyph.done, words->repeat});
  }
}

// Adds the current table, if it has any text.
void Styler::AddTable() {
  const std::size_t number = tables++;
  if (table_begin == std::string_view::npos) return;
  std::size_t end = table_begin;
  // One line more than rows, as that of the dashes is none.
  for (std::size_t i = 0; i <= row; ++i) {
    if (i > 0) ++end;
    end = std::min(source.find('\n', end), source.size());
    if (end == source.size() && i < row) return;
  }
  if (end > table_begin && source[end - 1] == '\r') --end;
  view.insets.push_back(
      {Inset::Kind::kTable, table_begin, end,
       std::string(source.substr(table_begin, end - table_begin))});
  drawn.push_back(number);
}

// Gets what the cells have, once it is known that there are tables.
void Styler::ReadTables() {
  if (drawn.empty()) return;
  const auto blocks = Parse(source);
  const auto all = TablesIn(blocks);
  std::size_t next = 0;
  for (Inset& inset : view.insets) {
    if (inset.kind != Inset::Kind::kTable) continue;
    const std::size_t number = drawn[next++];
    if (all.size() != tables) continue;
    auto read = std::make_shared<Block>(*all[number]);
    PlaceCells(*read, inset.source);
    inset.table = std::move(read);
  }
  // Blocks nested too deeply are read as text.
  std::erase_if(view.insets, [](const Inset& inset) {
    return inset.kind == Inset::Kind::kTable && inset.table == nullptr;
  });
}

void Styler::AddImage(std::size_t begin, std::size_t end) {
  const auto line = Trimmed(source.substr(begin, end - begin));
  if (!line.starts_with("![") || !line.ends_with(')')) return;
  const auto at = static_cast<std::size_t>(line.data() - source.data());
  if (view.bytes[at].look == Look::kCodeBlock ||
      view.bytes[at].look == Look::kTable) {
    return;
  }
  auto blocks = Parse(line);
  if (blocks.size() != 1 || blocks[0].spans.size() != 1 ||
      blocks[0].spans[0].image.empty()) {
    return;
  }
  const bool carriage = end > begin && source[end - 1] == '\r';
  view.insets.push_back({Inset::Kind::kImage, begin, carriage ? end - 1 : end,
                         std::move(blocks[0].spans[0].image)});
}

bool Digit(char c) {
  return c >= '0' && c <= '9';
}

// Handles the quote and list markers that start a line.
std::size_t Styler::Prefix(std::size_t begin, std::size_t end) {
  const auto blank = [&](std::size_t at) {
    return at < end && kBlank.find(source[at]) != std::string_view::npos;
  };
  std::size_t at = begin;
  while (at < end) {
    const char c = source[at];
    if (blank(at)) {
      ++at;
      continue;
    }
    if (c == '>') {
      view.glyphs.push_back({Glyph::Kind::kQuote, at, at + 1, at});
      ++at;
      continue;
    }
    const bool bullet = (c == '-' || c == '*' || c == '+') && blank(at + 1);
    if (!bullet && !Digit(c)) break;
    const std::size_t marker = at;
    if (bullet) {
      ++at;
    } else {
      while (at < end && Digit(source[at])) ++at;
      if (at < end) ++at;
    }
    std::size_t box = at;
    while (blank(box)) ++box;
    if (box + 3 <= end && source[box] == '[' && source[box + 2] == ']' &&
        std::string_view(" xX").find(source[box + 1]) !=
            std::string_view::npos &&
        (box + 3 == end || blank(box + 3))) {
      // The box replaces a bullet, but a number still says something.
      const auto lead = bullet ? marker : box;
      for (std::size_t i = lead; i < box; ++i) {
        view.bytes[i].look = Look::kHidden;
      }
      view.glyphs.push_back(
          {Glyph::Kind::kTask, box, box + 3, lead, source[box + 1] != ' '});
      at = box + 3;
    } else if (bullet) {
      view.glyphs.push_back({Glyph::Kind::kBullet, marker, at, marker});
    }
  }
  return at;
}

// Hides symbols between pieces of text, except those of images and of links
// that show nothing else.
void Styler::Gap(std::size_t begin, std::size_t end) {
  const auto gap = source.substr(begin, end - begin);
  if (gap.find_first_not_of(kBlank) == std::string_view::npos) return;
  const bool after_image = begin > 0 && image[begin - 1];
  if (after_image || gap.find("![") != std::string_view::npos ||
      gap.find("[](") != std::string_view::npos) {
    return;
  }
  for (std::size_t i = begin; i < end; ++i) view.bytes[i].look = Look::kHidden;
}

void Styler::Line(std::size_t begin, std::size_t end) {
  std::size_t first = begin;
  while (first < end && !text[first]) ++first;
  if (first < end && view.bytes[first].look == Look::kTable) {
    for (std::size_t i = begin; i < end; ++i) {
      if (!text[i]) view.bytes[i].look = Look::kTable;
    }
    return;
  }
  const auto line = source.substr(begin, end - begin);
  const auto start = line.find_first_not_of(kBlank);
  if (first == end) {
    if (start == std::string_view::npos) return;
    const auto body =
        line.substr(start, line.find_last_not_of(kBlank) - start + 1);
    const auto symbols = static_cast<std::size_t>(
        std::count(body.begin(), body.end(), body.front()));
    const auto blanks =
        static_cast<std::size_t>(std::count(body.begin(), body.end(), ' '));
    if (body.starts_with("```") || body.starts_with("~~~")) {
      for (std::size_t i = begin; i < std::min(end + 1, source.size()); ++i) {
        view.bytes[i].look = Look::kCodeBlock;
      }
      return;
    }
    // What the text of the line above is.
    std::size_t above = begin == 0 ? 0 : begin - 1;
    while (above > 0 &&
           kBlank.find(source[above - 1]) != std::string_view::npos) {
      --above;
    }
    const Look before = above == 0 ? Look::kSyntax : view.bytes[above - 1].look;
    if (before == Look::kTable) {
      for (std::size_t i = begin; i < end; ++i) {
        view.bytes[i].look = Look::kTable;
      }
      return;
    }
    if ((before == Look::kHeading1 || before == Look::kHeading2) &&
        text[above - 1]) {
      if (body != "-") return;
      // A dash would make the text a heading until the item has any text.
      for (std::size_t i = above; i-- > 0;) {
        if (view.bytes[i].look == before) {
          view.bytes[i].look = Look::kText;
        } else if (text[i]) {
          break;
        } else if (source[i] == '\n' && i > 0 && source[i - 1] == '\n') {
          break;
        }
      }
    }
    if ((body.front() == '-' || body.front() == '*' || body.front() == '_') &&
        symbols >= 3 && symbols + blanks == body.size()) {
      view.glyphs.push_back({Glyph::Kind::kRule, begin + start,
                             begin + start + body.size(), begin + start});
      return;
    }
    Prefix(begin, end);
    return;
  }
  std::size_t at = Prefix(begin, first);
  while (at < end) {
    if (text[at]) {
      ++at;
      continue;
    }
    std::size_t stop = at;
    while (stop < end && !text[stop]) ++stop;
    Gap(at, stop);
    at = stop;
  }
}

}  // namespace

LiveView ViewLive(std::string_view source) {
  Styler styler;
  styler.source = source;
  styler.view.bytes.resize(source.size());
  styler.text.resize(source.size());
  styler.image.resize(source.size());
  MD_PARSER parser{};
  parser.flags = MD_FLAG_TABLES | MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH |
                 MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML |
                 MD_FLAG_WIKILINKS;
  parser.enter_block = EnterBlock;
  parser.leave_block = LeaveBlock;
  parser.enter_span = EnterSpan;
  parser.leave_span = LeaveSpan;
  parser.text = Text;
  if (md_parse(source.data(), static_cast<MD_SIZE>(source.size()), &parser,
               &styler) != 0) {
    throw std::runtime_error(Tr("cannot read Markdown"));
  }
  styler.ReadTables();
  for (std::size_t begin = 0; begin < source.size();) {
    const auto stop = std::min(source.find('\n', begin), source.size());
    styler.Line(begin, stop);
    styler.AddImage(begin, stop);
    begin = stop + 1;
  }
  styler.AddDates();
  std::sort(styler.view.insets.begin(), styler.view.insets.end(),
            [](const Inset& a, const Inset& b) {
              return a.begin < b.begin;
            });
  return std::move(styler.view);
}

void MarkMissing(LiveView& view, std::string_view source,
                 const std::set<std::string>& targets) {
  for (auto& byte : view.bytes) byte.missing = false;
  for (auto& inset : view.insets) {
    if (!inset.table) continue;
    std::vector<Block> table = {*inset.table};
    MarkMissing(table, targets);
    inset.table = std::make_shared<const Block>(std::move(table.front()));
  }
  if (targets.empty()) return;
  for (const auto& link : FindWikiLinks(source)) {
    if (!targets.contains(link.target)) continue;
    for (auto at = link.begin; at < std::min(link.end, view.bytes.size());
         ++at) {
      view.bytes[at].missing = view.bytes[at].link;
    }
  }
}

}  // namespace mandua::markdown
