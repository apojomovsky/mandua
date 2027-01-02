#include "mandua/markdown.h"

#include <md4c.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>

#include "mandua/dates.h"
#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/tasks.h"
#include "mandua/text.h"
#include "mandua/wiki_links.h"

namespace mandua::markdown {
namespace {

void AppendUtf8(std::string& out, std::uint32_t code) {
  if (code == 0 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
    code = 0xFFFD;
  }
  if (code < 0x80) {
    out += static_cast<char>(code);
    return;
  }
  const int extra = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
  out +=
      static_cast<char>(((0xFF << (7 - extra)) & 0xFF) | (code >> (6 * extra)));
  for (int shift = 6 * (extra - 1); shift >= 0; shift -= 6) {
    out += static_cast<char>(0x80 | ((code >> shift) & 0x3F));
  }
}

// The references people type; others are left as written.
std::string Decode(std::string_view entity) {
  constexpr std::pair<std::string_view, std::uint32_t> named[] = {
      {"amp", '&'},      {"lt", '<'},       {"gt", '>'},       {"quot", '"'},
      {"apos", '\''},    {"nbsp", 0xA0},    {"copy", 0xA9},    {"reg", 0xAE},
      {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}};
  const auto name = entity.substr(1, entity.size() - 2);
  std::string out;
  if (name.starts_with('#')) {
    const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
    std::uint32_t code = 0;
    std::from_chars(name.data() + (hex ? 2 : 1), name.data() + name.size(),
                    code, hex ? 16 : 10);
    AppendUtf8(out, code);
    return out;
  }
  for (const auto& [known, code] : named) {
    if (name == known) {
      AppendUtf8(out, code);
      return out;
    }
  }
  return std::string(entity);
}

std::string Attribute(const MD_ATTRIBUTE& attribute) {
  std::string out;
  for (int i = 0;
       attribute.size > 0 && attribute.substr_offsets[i] < attribute.size;
       ++i) {
    const std::string_view part(
        attribute.text + attribute.substr_offsets[i],
        attribute.substr_offsets[i + 1] - attribute.substr_offsets[i]);
    out += attribute.substr_types[i] == MD_TEXT_ENTITY ? Decode(part)
                                                       : std::string(part);
  }
  return out;
}

struct Builder {
  std::string_view source;
  Block root;
  // Open blocks, outermost first. Only the last one grows, so the others
  // stay where they are.
  std::vector<Block*> open{&root};
  int flattened = 0;
  Span style;
  int bold = 0;
  int italic = 0;
  int strike = 0;
  // Of the row being read, where its texts begin and end in the source.
  std::vector<std::pair<std::size_t, std::size_t>> texts;
  // Whether the target of a link goes before the text that it shows.
  bool target = false;

  [[nodiscard]] bool InCell() const { return open.back()->kind == Kind::kCell; }

  // Whether there is a bar between cells at a place of the source.
  [[nodiscard]] bool Divides(std::size_t at) const {
    if (source[at] != '|') return false;
    std::size_t escapes = 0;
    while (escapes < at && source[at - escapes - 1] == '\\') ++escapes;
    return escapes % 2 == 0 &&
           std::none_of(texts.begin(), texts.end(), [&](const auto& text) {
             return at >= text.first && at < text.second;
           });
  }

  // Where inline content goes without moving above earlier nested blocks.
  std::vector<Span>& Spans() {
    Block& block = *open.back();
    if (block.children.empty()) return block.spans;
    if (flattened == 0 && block.children.back().kind != Kind::kParagraph) {
      block.children.emplace_back();
    }
    return block.children.back().spans;
  }

  // Whether this is the text of a task that is done. Those inside it are apart.
  [[nodiscard]] bool Finished() const {
    for (auto block = open.rbegin(); block != open.rend(); ++block) {
      const Kind kind = (*block)->kind;
      if (kind == Kind::kCode || kind == Kind::kTable) return false;
      if (kind == Kind::kItem) return (*block)->task.value_or(false);
    }
    return false;
  }

  void Add(std::string text) {
    Span span = style;
    span.text = std::move(text);
    span.bold = bold > 0;
    span.italic = italic > 0;
    span.done = span.image.empty() && Finished();
    span.strike = strike > 0 || span.done;
    auto& spans = Spans();
    // Pieces of one image description or code block belong together.
    if (!spans.empty() && !spans.back().line_break &&
        (open.back()->kind == Kind::kCode ||
         (!span.image.empty() && spans.back().image == span.image))) {
      spans.back().text += span.text;
    } else {
      spans.push_back(std::move(span));
    }
  }
};

// Adds the cells of a row that are two bars together, which the parser skips
// and makes up for at the end.
void AddSkippedCells(const Builder& builder, Block& row) {
  if (!row.begin || builder.texts.empty()) return;
  const auto& source = builder.source;
  const auto above = source.rfind('\n', *row.begin);
  const auto begin = above == std::string_view::npos ? 0 : above + 1;
  const auto end = std::min(source.find('\n', begin), source.size());
  auto& cells = row.children;
  std::vector<Side> sides;
  for (const Block& cell : cells) sides.push_back(cell.side);
  const std::size_t count = cells.size();
  std::size_t bars = 0;
  // Without a bar before the first text, that text is a cell already.
  std::size_t before = 1;
  for (std::size_t at = begin; at < end; ++at) {
    if (!builder.Divides(at)) continue;
    if (bars == 0 && builder.texts.front().first > at) before = 0;
    ++bars;
    if (at + 1 >= end || !builder.Divides(at + 1)) continue;
    const std::size_t place = bars - 1 + before;
    if (place >= count) break;
    Block cell;
    cell.kind = Kind::kCell;
    cells.insert(cells.begin() + static_cast<std::ptrdiff_t>(place),
                 std::move(cell));
  }
  cells.resize(count);
  for (std::size_t i = 0; i < count; ++i) cells[i].side = sides[i];
}

// Names the date of a task in full, as this is read on any day.
void NameDate(Block& item) {
  auto* spans = &item.spans;
  if (spans->empty() && !item.children.empty() &&
      item.children.front().kind == Kind::kParagraph) {
    spans = &item.children.front().spans;
  }
  for (Span& span : *spans) {
    if (span.line_break) return;
    if (span.code || !span.link.empty() || !span.image.empty()) continue;
    if (const auto words = FindDue(span.text)) {
      span.text.replace(
          words->begin, words->end - words->begin,
          WithRemind(WithRepeat(FullDate(words->due), words->repeat),
                     words->due));
      return;
    }
  }
}

std::optional<Kind> KindOf(MD_BLOCKTYPE type) {
  switch (type) {
    case MD_BLOCK_P:
      return Kind::kParagraph;
    case MD_BLOCK_H:
      return Kind::kHeading;
    case MD_BLOCK_CODE:
      return Kind::kCode;
    case MD_BLOCK_QUOTE:
      return Kind::kQuote;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
      return Kind::kList;
    case MD_BLOCK_LI:
      return Kind::kItem;
    case MD_BLOCK_HR:
      return Kind::kRule;
    case MD_BLOCK_TABLE:
      return Kind::kTable;
    case MD_BLOCK_TR:
      return Kind::kRow;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
      return Kind::kCell;
    default:
      return std::nullopt;
  }
}

// Splits the text of a code block where its ink changes.
void ColourSpans(Block& block) {
  const std::string code = CodeOf(block);
  const auto runs = ColourCode(block.language, code);
  if (runs.empty()) return;
  block.spans.clear();
  std::size_t at = 0;
  const auto add = [&](std::size_t end, Ink ink) {
    if (end > at) {
      Span span;
      span.text = code.substr(at, end - at);
      span.ink = ink;
      block.spans.push_back(std::move(span));
    }
    at = end;
  };
  for (const auto& run : runs) {
    add(run.begin, Ink::kPlain);
    add(run.end, run.ink);
  }
  add(code.size(), Ink::kPlain);
}

int EnterBlock(MD_BLOCKTYPE type, void* detail, void* data) {
  auto& builder = *static_cast<Builder*>(data);
  if (type == MD_BLOCK_TH) builder.open.back()->header = true;
  if (type == MD_BLOCK_TR) builder.texts.clear();
  const auto kind = KindOf(type);
  if (!kind) return 0;
  if (builder.open.size() > static_cast<std::size_t>(kMaxDepth)) {
    ++builder.flattened;
    return 0;
  }
  Block block;
  block.kind = *kind;
  if (type == MD_BLOCK_H) {
    block.level =
        static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level);
  } else if (type == MD_BLOCK_OL) {
    block.ordered = true;
    block.level =
        static_cast<int>(static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start);
  } else if (type == MD_BLOCK_CODE) {
    block.language =
        Attribute(static_cast<MD_BLOCK_CODE_DETAIL*>(detail)->lang);
  } else if (type == MD_BLOCK_TH || type == MD_BLOCK_TD) {
    const auto align = static_cast<MD_BLOCK_TD_DETAIL*>(detail)->align;
    block.side = align == MD_ALIGN_RIGHT    ? Side::kRight
                 : align == MD_ALIGN_CENTER ? Side::kCentre
                                            : Side::kLeft;
  } else if (type == MD_BLOCK_LI) {
    const auto& item = *static_cast<MD_BLOCK_LI_DETAIL*>(detail);
    if (item.is_task) block.task = item.task_mark != ' ';
  }
  auto& children = builder.open.back()->children;
  children.push_back(std::move(block));
  builder.open.push_back(&children.back());
  return 0;
}

int LeaveBlock(MD_BLOCKTYPE type, void*, void* data) {
  auto& builder = *static_cast<Builder*>(data);
  if (!KindOf(type)) return 0;
  if (builder.flattened > 0) {
    --builder.flattened;
    return 0;
  }
  Block& block = *builder.open.back();
  if (block.kind == Kind::kCode && !block.spans.empty() &&
      block.spans.back().text.ends_with('\n')) {
    block.spans.back().text.pop_back();
  }
  if (block.kind == Kind::kCode) ColourSpans(block);
  if (block.task) NameDate(block);
  if (block.kind == Kind::kRow) AddSkippedCells(builder, block);
  builder.open.pop_back();
  return 0;
}

int EnterSpan(MD_SPANTYPE type, void* detail, void* data) {
  auto& builder = *static_cast<Builder*>(data);
  if (type == MD_SPAN_STRONG) ++builder.bold;
  if (type == MD_SPAN_EM) ++builder.italic;
  if (type == MD_SPAN_DEL) ++builder.strike;
  if (type == MD_SPAN_CODE) builder.style.code = true;
  if (type == MD_SPAN_A) {
    builder.style.link =
        Attribute(static_cast<MD_SPAN_A_DETAIL*>(detail)->href);
  }
  if (type == MD_SPAN_WIKILINK) {
    builder.style.link =
        Attribute(static_cast<MD_SPAN_WIKILINK_DETAIL*>(detail)->target);
    builder.style.wiki = true;
    // In a table, the bar before the text that it shows is escaped.
    const auto bar = builder.style.link.find('|');
    if (builder.InCell() && bar != std::string::npos) {
      builder.style.link.resize(bar);
      builder.target = true;
    }
  }
  if (type == MD_SPAN_IMG) {
    builder.style.image =
        Attribute(static_cast<MD_SPAN_IMG_DETAIL*>(detail)->src);
    // It may have no description.
    builder.Add("");
  }
  return 0;
}

int LeaveSpan(MD_SPANTYPE type, void*, void* data) {
  auto& builder = *static_cast<Builder*>(data);
  if (type == MD_SPAN_STRONG) --builder.bold;
  if (type == MD_SPAN_EM) --builder.italic;
  if (type == MD_SPAN_DEL) --builder.strike;
  if (type == MD_SPAN_CODE) builder.style.code = false;
  if (type == MD_SPAN_A) builder.style.link.clear();
  if (type == MD_SPAN_WIKILINK) {
    builder.style.link.clear();
    builder.style.wiki = false;
    builder.target = false;
  }
  if (type == MD_SPAN_IMG) builder.style.image.clear();
  return 0;
}

int Text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* data) {
  auto& builder = *static_cast<Builder*>(data);
  const std::string_view piece(text, size);
  // Some pieces are not from the note, such as the end of a line of code.
  const auto& source = builder.source;
  if (std::less_equal<>()(source.data(), text) &&
      std::less<>()(text, source.data() + source.size())) {
    for (Block* block : builder.open) {
      if (!block->begin) {
        block->begin = static_cast<std::size_t>(text - source.data());
      }
    }
    if (builder.InCell()) {
      const auto begin = static_cast<std::size_t>(text - source.data());
      builder.texts.emplace_back(begin, begin + size);
    }
  }
  if (builder.target) {
    const auto bar = piece.find('|');
    if (bar == std::string_view::npos) return 0;
    builder.target = false;
    if (bar + 1 < piece.size()) {
      builder.Add(std::string(piece.substr(bar + 1)));
    }
    return 0;
  }
  if (type == MD_TEXT_BR || type == MD_TEXT_SOFTBR) {
    // Strict Markdown joins the lines at some of these.
    Span span;
    span.line_break = true;
    builder.Spans().push_back(std::move(span));
  } else if (type == MD_TEXT_ENTITY) {
    builder.Add(Decode(piece));
  } else if (type == MD_TEXT_NULLCHAR) {
    builder.Add("\xEF\xBF\xBD");
  } else if (type == MD_TEXT_CODE && builder.InCell()) {
    // The backslash is of the table, not of the code.
    std::string code(piece);
    for (std::size_t at = 0; (at = code.find("\\|", at)) != std::string::npos;
         ++at) {
      code.erase(at, 1);
    }
    builder.Add(std::move(code));
  } else {
    builder.Add(std::string(piece));
  }
  return 0;
}

std::string Unescape(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    unsigned value = 0;
    if (text[i] == '%' && i + 2 < text.size() &&
        std::from_chars(text.data() + i + 1, text.data() + i + 3, value, 16)
                .ptr == text.data() + i + 3) {
      out += static_cast<char>(value);
      i += 2;
    } else {
      out += text[i];
    }
  }
  return out;
}

std::string Escape(std::string_view text) {
  std::string out;
  for (const char c : text) {
    if (c == '&') {
      out += "&amp;";
    } else if (c == '<') {
      out += "&lt;";
    } else if (c == '>') {
      out += "&gt;";
    } else if (c == '"') {
      out += "&quot;";
    } else {
      out += c;
    }
  }
  return out;
}

class Html {
 public:
  explicit Html(const HtmlStyle& style) : style_(style) {}

  std::string Page(const std::vector<Block>& blocks) {
    out_ = "<html><body bgcolor=\"" + style_.background + "\" text=\"" +
           style_.text + "\" link=\"" + style_.link + "\">" +
           Room(style_.above) + "<center><table width=\"" +
           std::to_string(style_.width) +
           "\" cellpadding=\"0\" cellspacing=\"0\"><tr><td>";
    Blocks(blocks);
    out_ +=
        "</td></tr></table></center>" + Room(style_.below) + "</body></html>";
    return std::move(out_);
  }

 private:
  static std::string Room(int height) {
    if (height <= 0) return "";
    return "<room height=\"" + std::to_string(height) + "\">";
  }

  void Blocks(const std::vector<Block>& blocks) {
    for (const Block& block : blocks) One(block);
  }

  void Contents(const Block& block) {
    Spans(block.spans);
    Blocks(block.children);
  }

  // A leading paragraph is written inline, so it starts where its container
  // does instead of on the next line.
  void Tight(const Block& block) {
    Spans(block.spans);
    auto child = block.children.begin();
    if (block.spans.empty() && child != block.children.end() &&
        child->kind == Kind::kParagraph) {
      Contents(*child++);
    }
    for (; child != block.children.end(); ++child) One(*child);
  }

  int Measure(std::string_view text) const {
    return style_.measure ? style_.measure(text)
                          : 8 * static_cast<int>(text.size());
  }

  // Leaves room above, except at the start.
  void Gap() {
    if (nesting_ == 0 && !first_) out_ += "<p>";
    first_ = false;
  }

  void Place(const Block& block) {
    if (!block.begin) return;
    out_ += "<place at=\"" + std::to_string(*block.begin) + "\">";
  }

  // Unlike `<pre>`, this leaves no empty line above the code.
  [[nodiscard]] const std::string* InkOf(Ink ink) const {
    switch (ink) {
      case Ink::kKeyword:
        return &style_.code_keyword;
      case Ink::kString:
        return &style_.code_string;
      case Ink::kNumber:
        return &style_.code_number;
      case Ink::kComment:
        return &style_.muted;
      case Ink::kPlain:
        break;
    }
    return nullptr;
  }

  void Code(const Block& block) {
    Figure figure;
    if (style_.diagram && IsDiagram(block)) {
      figure = style_.diagram(CodeOf(block));
    }
    if (!figure.html.empty()) {
      out_ += figure.html;
      return;
    }
    out_ +=
        "<table width=\"100%\" cellpadding=\"10\" cellspacing=\"0\"><tr>"
        "<td bgcolor=\"" +
        style_.raised + "\"><font size=\"2\" color=\"" + style_.code +
        "\"><tt>";
    // Lines without text would not be as high as the others.
    bool empty = true;
    const auto fill = [&] {
      if (empty) out_ += "&nbsp;";
      empty = true;
    };
    for (const Span& span : block.spans) {
      const std::string* colour = InkOf(span.ink);
      if (colour != nullptr) out_ += "<font color=\"" + *colour + "\">";
      for (const char c : span.text) {
        if (c == '\n') {
          fill();
          out_ += "<br>";
          continue;
        }
        empty = false;
        if (c == ' ') {
          out_ += "&nbsp;";
        } else if (c == '\t') {
          out_ += "&nbsp;&nbsp;&nbsp;&nbsp;";
        } else {
          out_ += Escape({&c, 1});
        }
      }
      if (colour != nullptr) out_ += "</font>";
    }
    fill();
    out_ += "</tt></font>";
    if (!figure.problem.empty()) {
      out_ += "<br><font color=\"" + style_.muted + "\">" +
              Escape(figure.problem) + "</font>";
    }
    out_ += "</td></tr></table>";
  }

  void One(const Block& block) {
    // Another paragraph of an item or quote also needs room.
    if (block.kind == Kind::kParagraph && nesting_ > 0) out_ += "<p>";
    Gap();
    if (nesting_ == 0) Place(block);
    switch (block.kind) {
      case Kind::kHeading: {
        const int size = std::max(7 - block.level, 4);
        out_ += "<font size=\"" + std::to_string(size) + "\" color=\"" +
                style_.bright + "\"><b>";
        Contents(block);
        out_ += "</b></font>";
        break;
      }
      case Kind::kCode:
        Code(block);
        break;
      case Kind::kQuote:
        out_ +=
            "<table width=\"100%\" cellpadding=\"0\" cellspacing=\"0\"><tr>"
            "<td width=\"3\" bgcolor=\"" +
            style_.accent + "\"></td><td width=\"" +
            std::to_string(std::max(Measure("> ") - 3, 1)) +
            "\"></td><td><font color=\"" + style_.muted + "\">";
        ++nesting_;
        Tight(block);
        --nesting_;
        out_ += "</font></td></tr></table>";
        break;
      case Kind::kList:
        List(block);
        break;
      case Kind::kRule:
        out_ += "<mark kind=\"rule\">";
        break;
      case Kind::kTable:
        Table(block);
        break;
      default:
        Contents(block);
    }
  }

  // The viewer's own lists have other marks, and none for tasks.
  void List(const Block& list) {
    int number = list.level;
    out_ += "<table width=\"100%\" cellpadding=\"0\" cellspacing=\"0\">";
    ++nesting_;
    for (const Block& item : list.children) {
      const std::string label = std::to_string(number++) + ".";
      const bool numbered = list.ordered && !item.task;
      const int width = Measure(item.task      ? "[ ] "
                                : list.ordered ? label + " "
                                               : "- ");
      const std::string kind = !item.task   ? "bullet"
                               : *item.task ? "done"
                                            : "task";
      out_ += "<tr><td width=\"" + std::to_string(width) +
              "\" valign=\"top\">" +
              (numbered ? label : "<mark kind=\"" + kind + "\">") +
              "</td><td valign=\"top\">";
      if (nesting_ == 1) Place(item);
      Tight(item);
      out_ += "</td></tr>";
    }
    --nesting_;
    out_ += "</table>";
  }

  void Table(const Block& table) {
    out_ += "<table cellpadding=\"4\" cellspacing=\"1\" bgcolor=\"" +
            style_.border + "\">";
    for (const Block& row : table.children) {
      out_ += "<tr>";
      for (const Block& cell : row.children) {
        out_ += "<td bgcolor=\"" +
                (row.header ? style_.raised : style_.background) + "\"" +
                (cell.side == Side::kRight    ? " align=\"right\""
                 : cell.side == Side::kCentre ? " align=\"center\""
                                              : "") +
                ">";
        // The padding is the same on every side, and more is needed here.
        out_ += row.header ? "&nbsp;<b>" : "&nbsp;";
        Contents(cell);
        out_ += row.header ? "</b>&nbsp;" : "&nbsp;";
        out_ += "</td>";
      }
      out_ += "</tr>";
    }
    out_ += "</table>";
  }

  void Spans(const std::vector<Span>& spans) {
    for (const Span& span : spans) {
      if (span.line_break) {
        out_ += "<br>";
        continue;
      }
      std::string open;
      std::string close;
      const auto wrap = [&](const std::string& start, const std::string& end) {
        open += start;
        close.insert(0, end);
      };
      if (span.done) wrap("<font color=\"" + style_.muted + "\">", "</font>");
      if (!span.link.empty()) {
        const std::string scheme = span.wiki ? "wiki:" : "";
        wrap("<a href=\"" + scheme + Escape(span.link) + "\">", "</a>");
        if (span.missing) {
          wrap("<font color=\"" + style_.muted + "\"><u>", "</u></font>");
        }
      }
      if (span.bold) wrap("<b>", "</b>");
      if (span.italic) wrap("<i>", "</i>");
      if (span.strike) wrap("<del>", "</del>");
      if (span.code) {
        wrap("<font size=\"2\" color=\"" + style_.code + "\" bgcolor=\"" +
                 style_.raised + "\"><tt>",
             "</tt></font>");
      }
      out_ += open + Inline(span) + close;
    }
  }

  std::string Inline(const Span& span) {
    if (span.image.empty()) return Escape(span.text);
    const auto image = style_.image ? style_.image(span.image) : std::nullopt;
    if (!image) {
      return "[image: " + Escape(span.text.empty() ? span.image : span.text) +
             "]";
    }
    std::string tag = "<img src=\"" + Escape(image->location) + "\"";
    if (image->width > 0) {
      tag += " width=\"" + std::to_string(image->width) + "\"";
    }
    return tag + " alt=\"" + Escape(span.text) + "\">";
  }

  const HtmlStyle& style_;
  std::string out_;
  // Depth of lists and quotes.
  int nesting_ = 0;
  bool first_ = true;
};

}  // namespace

std::vector<Block> Parse(std::string_view source) {
  MD_PARSER parser{};
  parser.flags = MD_FLAG_TABLES | MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH |
                 MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML |
                 MD_FLAG_WIKILINKS;
  parser.enter_block = EnterBlock;
  parser.leave_block = LeaveBlock;
  parser.enter_span = EnterSpan;
  parser.leave_span = LeaveSpan;
  parser.text = Text;
  Builder builder;
  builder.source = source;
  if (md_parse(source.data(), static_cast<MD_SIZE>(source.size()), &parser,
               &builder) != 0) {
    throw std::runtime_error(Tr("Cannot read this Markdown"));
  }
  return std::move(builder.root.children);
}

std::string CodeOf(const Block& block) {
  std::string code;
  for (const Span& span : block.spans) code += span.text;
  return code;
}

std::vector<std::string> DiagramsIn(const std::vector<Block>& blocks) {
  std::vector<std::string> found;
  for (const Block& block : blocks) {
    if (IsDiagram(block)) found.push_back(CodeOf(block));
    for (auto& inner : DiagramsIn(block.children)) {
      found.push_back(std::move(inner));
    }
  }
  return found;
}

void MarkMissing(std::vector<Block>& blocks,
                 const std::set<std::string>& targets) {
  // As deep as kMaxDepth.
  for (auto& block : blocks) {  // NOLINT(misc-no-recursion)
    for (auto& span : block.spans) {
      span.missing = span.wiki && targets.contains(span.link);
    }
    MarkMissing(block.children, targets);
  }
}

bool IsDiagram(const Block& block) {
  return block.kind == Kind::kCode && FoldCase(block.language) == "mermaid";
}

std::optional<std::size_t> FindHeading(std::string_view source,
                                       std::string_view heading) {
  const auto letters = [](std::string_view text) {
    std::u32string kept;
    for (const char32_t c : FoldLetters(text).letters) {
      if (c >= 0x80 || (c >= U'a' && c <= U'z') || (c >= U'0' && c <= U'9')) {
        kept += c;
      }
    }
    return kept;
  };
  const auto wanted = letters(heading);
  if (wanted.empty()) return std::nullopt;
  const std::function<std::optional<std::size_t>(const std::vector<Block>&)>
      find =
          [&](const std::vector<Block>& blocks) -> std::optional<std::size_t> {
    for (const auto& block : blocks) {
      if (block.kind == Kind::kHeading && block.begin) {
        std::string text;
        for (const auto& span : block.spans) text += span.text;
        if (letters(text) == wanted) {
          const auto before = *block.begin == 0
                                  ? std::string_view::npos
                                  : source.rfind('\n', *block.begin - 1);
          return before == std::string_view::npos ? 0 : before + 1;
        }
      }
      if (const auto nested = find(block.children)) return nested;
    }
    return std::nullopt;
  };
  return find(Parse(source));
}

namespace {

// Looks for the link between brackets, or alone, around a place.
struct AddressFinder {
  std::string_view source;
  std::size_t at = 0;
  std::string target;
  // What it shows, if that is in the source.
  std::size_t first = std::string_view::npos;
  std::size_t last = 0;
  bool inside = false;
  std::optional<Link> found = {};

  void End() {
    inside = false;
    if (found || first == std::string_view::npos) return;
    // The marks of bold and others come before the bracket.
    const auto close = source.find_first_not_of("*_~`", last);
    if (close != std::string_view::npos && source[close] == ']') {
      const auto open = source.rfind('[', first);
      if (open != std::string_view::npos) first = open;
      last = close + 1;
      const char next = last < source.size() ? source[last] : ' ';
      if (next == '(') {
        int depth = 0;
        for (; last < source.size() && source[last] != '\n'; ++last) {
          if (source[last] == '(') ++depth;
          if (source[last] == ')' && --depth == 0) break;
        }
        ++last;
      } else if (next == '[') {
        last = std::min(source.find(']', last), source.size() - 1) + 1;
      }
    }
    if (at >= first && at < last) found = Link{target, false};
  }
};

}  // namespace

std::optional<Link> LinkAt(std::string_view source, std::size_t at) {
  for (auto& link : FindWikiLinks(source)) {
    if (at >= link.begin && at < link.end) {
      return Link{std::move(link.target), true};
    }
  }
  const auto nothing = [](MD_BLOCKTYPE, void*, void*) {
    return 0;
  };
  MD_PARSER parser{};
  parser.flags = MD_FLAG_TABLES | MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH |
                 MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML |
                 MD_FLAG_WIKILINKS;
  parser.enter_block = nothing;
  parser.leave_block = nothing;
  parser.enter_span = [](MD_SPANTYPE type, void* detail, void* data) {
    if (type == MD_SPAN_A) {
      auto& finder = *static_cast<AddressFinder*>(data);
      finder.target = Attribute(static_cast<MD_SPAN_A_DETAIL*>(detail)->href);
      finder.first = std::string_view::npos;
      finder.inside = true;
    }
    return 0;
  };
  parser.leave_span = [](MD_SPANTYPE type, void*, void* data) {
    if (type == MD_SPAN_A) static_cast<AddressFinder*>(data)->End();
    return 0;
  };
  parser.text = [](MD_TEXTTYPE, const MD_CHAR* text, MD_SIZE size, void* data) {
    auto& finder = *static_cast<AddressFinder*>(data);
    const char* begin = finder.source.data();
    // Some text, such as line breaks, is not part of the source.
    if (!finder.inside || std::less<>()(text, begin) ||
        !std::less<>()(text, begin + finder.source.size())) {
      return 0;
    }
    const auto place = static_cast<std::size_t>(text - begin);
    finder.first = std::min(finder.first, place);
    finder.last = place + size;
    return 0;
  };
  AddressFinder finder{source, at, {}};
  if (md_parse(source.data(), static_cast<MD_SIZE>(source.size()), &parser,
               &finder) != 0) {
    return std::nullopt;
  }
  return finder.found;
}

bool IsWebAddress(std::string_view target) {
  const auto starts = [target](std::string_view scheme) {
    return target.size() > scheme.size() &&
           std::equal(scheme.begin(), scheme.end(), target.begin(),
                      [](char wanted, char c) {
                        return wanted == (c >= 'A' && c <= 'Z' ? c + 32 : c);
                      });
  };
  return (starts("http://") || starts("https://")) &&
         std::none_of(target.begin(), target.end(), [](unsigned char c) {
           return c <= ' ' || c == 0x7f;
         });
}

std::string LinkedHeading(std::string_view target) {
  const auto hash = target.find('#');
  return hash == std::string_view::npos ? std::string()
                                        : Unescape(target.substr(hash + 1));
}

std::optional<std::string> LinkedPath(std::string_view note_id,
                                      std::string_view target) {
  target = target.substr(0, target.find_first_of("#?"));
  // A colon means a scheme such as https: or mailto:.
  if (target.empty() || target.front() == '/' ||
      target.find(':') != std::string_view::npos) {
    return std::nullopt;
  }
  const std::string decoded = Unescape(target);
  if (decoded.starts_with('/') ||
      std::any_of(decoded.begin(), decoded.end(), [](unsigned char c) {
        return c < 0x20 || c == '\\';
      })) {
    return std::nullopt;
  }
  const auto slash = note_id.find_last_of('/');
  std::string joined(
      slash == std::string_view::npos ? "" : note_id.substr(0, slash + 1));
  joined += decoded;
  std::vector<std::string_view> parts;
  const std::string_view all = joined;
  for (std::size_t start = 0; start <= all.size();) {
    const auto end = std::min(all.find('/', start), all.size());
    const auto part = all.substr(start, end - start);
    start = end + 1;
    if (part.empty() || part == ".") continue;
    if (part == "..") {
      if (parts.empty()) return std::nullopt;
      parts.pop_back();
    } else if (part.front() == '.') {
      return std::nullopt;
    } else {
      parts.push_back(part);
    }
  }
  std::string path;
  for (const auto part : parts) {
    if (!path.empty()) path += '/';
    path += part;
  }
  // On Windows, one like C:/x would lead out of the notes.
  if (!IsSafeRelativePath(path)) return std::nullopt;
  return path;
}

std::string ToHtml(const std::vector<Block>& blocks, const HtmlStyle& style) {
  return Html(style).Page(blocks);
}

}  // namespace mandua::markdown
