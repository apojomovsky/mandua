#include "mandua/pdf.h"

#include <mandua_pdf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/code.h"
#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown.h"
#include "mandua/settings.h"
#include "mandua/table.h"
#include "mandua/text.h"
#include "mandua/theme.h"

namespace mandua::pdf {
namespace {

using Json = nlohmann::json;
using markdown::Block;
using markdown::Kind;
using markdown::Span;

constexpr double kPointsPerMillimetre = 72 / 25.4;
constexpr double kPointsPerPixel = 72.0 / 96;
// Units that the text of a diagram has.
constexpr double kDiagramText = 16;
// The part of a page that a picture can take, which leaves room for the
// headings that go with it.
constexpr double kTallest = 0.75;
constexpr const char* kPageNumbers = "{page} / {pages}";
constexpr std::size_t kLargestPicture = 64U << 20U;

// Colours for paper, whatever the theme of the app.
constexpr const char* kText = "#1f1f26";
constexpr const char* kBright = "#111116";
constexpr const char* kMuted = "#62626e";
constexpr const char* kRaised = "#f3f3f6";
constexpr const char* kBorder = "#d3d3db";
constexpr const char* kCode = "#1d5c40";
constexpr const char* kKeyword = "#2d5fae";
constexpr const char* kNumber = "#7d4a0d";

ManduaPdfSlice Slice(std::string_view bytes) {
  return {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()};
}

std::string Take(ManduaPdfBuffer buffer) {
  std::string bytes;
  if (buffer.data != nullptr) {
    bytes.assign(reinterpret_cast<const char*>(buffer.data), buffer.size);
  }
  mandua_pdf_release(buffer);
  return bytes;
}

std::string ReadBytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

std::string Hex(std::uint32_t colour) {
  constexpr const char* digits = "0123456789abcdef";
  std::string text = "#";
  for (int shift = 20; shift >= 0; shift -= 4) {
    text += digits[(colour >> shift) & 0xfU];
  }
  return text;
}

std::string NameOf(const std::string& id) {
  return id.substr(id.find_last_of('/') + 1);
}

std::string Today() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  std::array<char, 16> text{};
  return {text.data(),
          std::strftime(text.data(), text.size(), "%Y-%m-%d", &local)};
}

// Fills in what a header or footer mentions.
std::string Filled(std::string text, const std::string& title, int page,
                   std::size_t pages) {
  const std::array<std::pair<std::string_view, std::string>, 4> values = {
      {{"{title}", title},
       {"{date}", Today()},
       {"{page}", std::to_string(page)},
       {"{pages}", std::to_string(pages)}}};
  std::string out;
  for (std::size_t at = 0; at < text.size();) {
    const auto* const found =
        std::find_if(values.begin(), values.end(), [&](const auto& value) {
          return text.compare(at, value.first.size(), value.first) == 0;
        });
    if (found == values.end()) {
      out += text[at++];
    } else {
      out += found->second;
      at += found->first.size();
    }
  }
  return out;
}

std::size_t LetterSize(std::string_view text, std::size_t at) {
  std::size_t end = at + 1;
  while (end < text.size() &&
         (static_cast<unsigned char>(text[end]) & 0xc0U) == 0x80) {
    ++end;
  }
  return end - at;
}

// Whether lines can end after any letter, as in Chinese and Japanese.
bool IsIdeograph(std::string_view letter) {
  // From U+2E80 to U+9FFF, hangul, and wide forms.
  if (letter.size() == 4) return static_cast<unsigned char>(letter[1]) >= 0xa0;
  if (letter.size() != 3) return false;
  const auto first = static_cast<unsigned char>(letter[0]);
  const auto second = static_cast<unsigned char>(letter[1]);
  return (first == 0xe2 && second >= 0xba) ||
         (first >= 0xe3 && first <= 0xe9) || (first >= 0xea && first <= 0xed) ||
         (first == 0xef && second >= 0xbc);
}

struct Style {
  std::uint32_t face = 0;
  double size = 0;
  std::string colour;
  bool strike = false;
  // Address that it opens.
  std::string link;
  bool operator==(const Style&) const = default;
};

// Text of one style, with the part of the document that it belongs to.
struct Piece {
  std::string text;
  Style style;
  int part = 0;
  bool line_break = false;
};

// What goes behind some rows, such as the background of code.
struct Backdrop {
  int id = 0;
  double x = 0;
  double width = 0;
  std::string colour;
  double radius = 0;
};

// The items of a page, those behind and those in front.
struct Page {
  Json under = Json::array();
  Json items = Json::array();
  Json over = Json::array();
};

// The least that is not split between pages.
struct Row {
  // Room before it, unless it begins a page.
  double before = 0;
  double height = 0;
  // Whether the next one has to be on the same page.
  bool with_next = false;
  std::vector<Backdrop> backdrops = {};
  // Draws it with its top at a height. If it is not the first time, as with
  // the header of a table, it is only decoration.
  std::function<void(Page& page, double top, bool again)> draw = nullptr;
  // Rows that go first if this one begins a page.
  std::shared_ptr<const std::vector<Row>> header = nullptr;
  // What the outline says, for a heading.
  int level = 0;
  std::string title = {};
};

using Rows = std::vector<Row>;

struct Heading {
  int level = 0;
  std::string title;
  std::size_t page = 0;
  double top = 0;
};

Json At(double x, double y, double width, double height) {
  return Json::array({x, y, width, height});
}

void KeepTogether(Rows& rows, std::size_t first) {
  for (std::size_t i = first; i + 1 < rows.size(); ++i) {
    rows[i].with_next = true;
  }
}

// Neither the first nor the last line of some is alone on a page.
void KeepPairs(Rows& rows, std::size_t first) {
  const std::size_t count = rows.size() - first;
  if (count < 2) return;
  rows[first].with_next = true;
  rows[rows.size() - 2].with_next = true;
}

}  // namespace

// Measures and writes.
class Exporter::Engine {
 public:
  Engine(const std::vector<std::filesystem::path>& fonts,
         const std::string& text_font, const std::string& code_font)
      : text_font_(text_font), code_font_(code_font) {
    std::vector<std::string> files;
    files.reserve(fonts.size());
    std::vector<ManduaPdfSlice> slices;
    for (const auto& font : fonts) {
      files.push_back(ReadBytes(font));
      slices.push_back(Slice(files.back()));
    }
    ManduaPdfBuffer problem{};
    pdf_ = mandua_pdf_new(slices.data(), slices.size(), Slice(text_font),
                          Slice(code_font), &problem);
    if (pdf_ == nullptr) {
      const auto name = Take(problem);
      throw std::runtime_error(name.empty()
                                   ? Tr("The fonts of the app are missing")
                                   : Tr("The font {0} is not installed", name));
    }
  }
  ~Engine() { mandua_pdf_free(pdf_); }
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  bool Has(const std::string& text_font, const std::string& code_font) const {
    return text_font_ == text_font && code_font_ == code_font;
  }

  // Width of a line of text.
  double Width(const std::string& text, const Style& style) {
    if (text.empty()) return 0;
    // One that is long is not repeated.
    if (text.size() > 64) return Measure(text, style.face) * style.size;
    const auto [at, added] =
        widths_.try_emplace(static_cast<char>('0' + style.face) + text, 0.0F);
    if (added) at->second = Measure(text, style.face);
    return at->second * style.size;
  }

  std::optional<std::pair<double, double>> Extent(const std::string& file) {
    float width = 0;
    float height = 0;
    if (mandua_pdf_extent(pdf_, Slice(file), &width, &height) != 0 ||
        !(width > 0) || !(height > 0)) {
      return std::nullopt;
    }
    return std::pair{width, height};
  }

  // Letters that were left out since the last time.
  std::string Missing() {
    ManduaPdfBuffer out{};
    mandua_pdf_missing(pdf_, &out);
    return Take(out);
  }

  std::string Write(const Json& document,
                    const std::vector<std::string>& files) {
    const auto text =
        document.dump(-1, ' ', false, Json::error_handler_t::replace);
    std::vector<ManduaPdfSlice> slices;
    slices.reserve(files.size());
    for (const auto& file : files) slices.push_back(Slice(file));
    ManduaPdfBuffer out{};
    const int status =
        mandua_pdf_write(pdf_, Slice(text), slices.data(), slices.size(), &out);
    auto bytes = Take(out);
    if (status != 0) {
      throw std::runtime_error(Tr("The PDF could not be made: {0}", bytes));
    }
    return bytes;
  }

 private:
  float Measure(const std::string& text, std::uint32_t face) {
    return mandua_pdf_measure(pdf_, face, Slice(text));
  }

  const std::string text_font_;
  const std::string code_font_;
  ManduaPdf* pdf_ = nullptr;
  std::unordered_map<std::string, float> widths_;
};

namespace {

// Turns the elements of a note into rows, and those into pages.
template <typename Engine>
class Layout {
 public:
  Layout(Engine& engine, Diagrams& diagrams, const Source& source,
         const Format& format)
      : engine_(engine),
        diagrams_(diagrams),
        source_(source),
        format_(format),
        title_(NameOf(source.id)) {
    constexpr std::array<std::pair<double, double>, 5> sizes = {
        {{210, 297}, {148, 210}, {215.9, 279.4}, {215.9, 355.6}, {70, 150}}};
    const auto* const paper =
        std::find(std::begin(kPapers), std::end(kPapers), format.paper);
    auto [width, height] =
        sizes.at(static_cast<std::size_t>(paper - std::begin(kPapers)));
    if (format.landscape) std::swap(width, height);
    page_width_ = width * kPointsPerMillimetre;
    page_height_ = height * kPointsPerMillimetre;
    left_ = format.margins.left * kPointsPerMillimetre;
    right_ = page_width_ - format.margins.right * kPointsPerMillimetre;
    top_ = format.margins.top * kPointsPerMillimetre;
    bottom_ = page_height_ - format.margins.bottom * kPointsPerMillimetre;
    Settings settings = LoadSettings(source.root);
    settings.light_theme = true;
    accent_ =
        format.accent.empty() ? Hex(ColoursOf(settings).accent) : format.accent;
    usual_ = {0, format.text_size, kText, false, {}};
  }

  Document Make() {
    const auto blocks = markdown::Parse(source_.text);
    Rows rows;
    Place body{left_, right_ - left_, usual_, {}};
    Lay(blocks, body, rows, structure_);
    pages_.emplace_back();
    for (auto& row : rows) row.with_next &= &row != &rows.back();
    Paginate(rows);
    if (format_.contents && !headings_.empty()) AddContents();
    return Written();
  }

 private:
  // Where something goes, and what it takes from what it is in.
  struct Place {
    double x = 0;
    double width = 0;
    Style style;
    std::vector<Backdrop> backdrops;
  };

  // A line that is ready to be drawn.
  struct Line {
    std::vector<Piece> pieces;
    double width = 0;
  };

  double Leading(const Style& style) const {
    return style.size * format_.line_height;
  }
  double Gap() const { return format_.text_size * 0.75; }

  int NewPart() { return ++parts_; }

  static Json Node(const char* kind) {
    return {{"kind", kind}, {"has", Json::array()}};
  }

  void Lay(const std::vector<Block>& blocks, const Place& place, Rows& rows,
           Json& structure, bool tight = false) {
    bool first = true;
    for (const Block& block : blocks) {
      const std::size_t from = rows.size();
      Lay(block, place, rows, structure);
      if (rows.size() > from) {
        const double gap =
            block.kind == Kind::kHeading
                ? format_.text_size * (block.level <= 2 ? 1.7 : 1.3)
            : tight ? format_.text_size * 0.2
                    : Gap();
        if (!first) rows[from].before = std::max(rows[from].before, gap);
        first = false;
      }
    }
  }

  void Lay(const Block& block, const Place& place, Rows& rows,
           Json& structure) {
    switch (block.kind) {
      case Kind::kHeading:
        return LayHeading(block, place, rows, structure);
      case Kind::kCode:
        return markdown::IsDiagram(block)
                   ? LayDiagram(block, place, rows, structure)
                   : LayCode(block.language, markdown::CodeOf(block), place,
                             rows, structure);
      case Kind::kQuote:
        return LayQuote(block, place, rows, structure);
      case Kind::kList:
        return LayList(block, place, rows, structure);
      case Kind::kRule:
        return LayRule(place, rows);
      case Kind::kTable:
        return LayTable(block, place, rows, structure);
      default:
        LayText(block.spans, place, rows, structure);
        Lay(block.children, place, rows, structure);
    }
  }

  // Splits formatted text into pieces, and its links into elements of their
  // own.
  std::vector<Piece> PiecesOf(const std::vector<Span>& spans,
                              const Style& style, Json& has) {
    std::vector<Piece> pieces;
    std::string link;
    int part = 0;
    for (const Span& span : spans) {
      Piece piece;
      piece.line_break = span.line_break;
      piece.text = span.text;
      piece.style = style;
      if (!span.image.empty()) {
        piece.text =
            Tr("[image: {0}]", span.text.empty() ? span.image : span.text);
      }
      if (span.bold) piece.style.face |= MANDUA_PDF_BOLD;
      if (span.italic) piece.style.face |= MANDUA_PDF_ITALIC;
      if (span.done) piece.style.colour = kMuted;
      if (span.code) {
        piece.style.face |= MANDUA_PDF_CODE;
        piece.style.size *= 0.9;
        piece.style.colour = kCode;
      }
      piece.style.strike = span.strike;
      if (!span.wiki && (span.link.starts_with("http://") ||
                         span.link.starts_with("https://") ||
                         span.link.starts_with("mailto:"))) {
        piece.style.link = span.link;
        piece.style.colour = accent_;
      }
      if (part == 0 || piece.style.link != link) {
        link = piece.style.link;
        part = NewPart();
        if (link.empty()) {
          has.push_back(part);
        } else {
          Json node = Node("link");
          node["has"].push_back(part);
          has.push_back(node);
        }
      }
      piece.part = part;
      pieces.push_back(std::move(piece));
    }
    return pieces;
  }

  // Splits text where a line can end, into words with the spaces that follow.
  static std::vector<Piece> Words(const std::vector<Piece>& pieces) {
    std::vector<Piece> words;
    for (const Piece& piece : pieces) {
      if (piece.line_break) {
        words.push_back(piece);
        continue;
      }
      std::string word;
      const auto end = [&] {
        if (word.empty()) return;
        words.push_back({std::move(word), piece.style, piece.part, false});
        word.clear();
      };
      for (std::size_t at = 0; at < piece.text.size();) {
        const auto letter = piece.text.substr(at, LetterSize(piece.text, at));
        at += letter.size();
        const bool space = letter == " " || letter == "\t" || letter == "\n";
        word += space ? " " : letter;
        const bool more = at < piece.text.size();
        if (IsIdeograph(letter) ||
            (space && (!more || piece.text[at] != ' ')) ||
            ((letter == "-" || letter == "/") && word.size() > 3 && more &&
             piece.text[at] != letter[0])) {
          end();
        }
      }
      end();
    }
    return words;
  }

  static bool EndsLine(const Piece& word) {
    if (word.text.empty()) return true;
    const char last = word.text.back();
    if (last == ' ') return true;
    if ((last == '-' || last == '/') && word.text.size() > 3) return true;
    std::size_t start = word.text.size() - 1;
    while (start > 0 &&
           (static_cast<unsigned char>(word.text[start]) & 0xc0U) == 0x80) {
      --start;
    }
    return IsIdeograph(std::string_view(word.text).substr(start));
  }

  double WidthOf(const Piece& piece) {
    return engine_.Width(piece.text, piece.style);
  }

  // Without the spaces at the end, which do not take room.
  double Visible(const Piece& piece) {
    const auto end = piece.text.find_last_not_of(' ');
    if (end == std::string::npos) return 0;
    return engine_.Width(piece.text.substr(0, end + 1), piece.style);
  }

  // Width of a line as it is seen.
  double Extent(const Line& line) {
    if (line.pieces.empty()) return 0;
    const Piece& last = line.pieces.back();
    return line.width - WidthOf(last) + Visible(last);
  }

  // Puts words on lines of a width.
  std::vector<Line> Fill(const std::vector<Piece>& pieces, double width) {
    std::vector<Line> lines(1);
    const auto add = [](Line& line, Piece piece, double size) {
      line.width += size;
      if (!line.pieces.empty() && line.pieces.back().style == piece.style &&
          line.pieces.back().part == piece.part) {
        line.pieces.back().text += piece.text;
      } else {
        line.pieces.push_back(std::move(piece));
      }
    };
    const auto words = Words(pieces);
    for (std::size_t i = 0; i < words.size();) {
      if (words[i].line_break) {
        lines.emplace_back();
        ++i;
        continue;
      }
      // What has to be together, which can have several styles.
      std::size_t end = i + 1;
      while (end < words.size() && !words[end].line_break &&
             !EndsLine(words[end - 1])) {
        ++end;
      }
      double whole = 0;
      for (std::size_t j = i; j + 1 < end; ++j) whole += WidthOf(words[j]);
      whole += Visible(words[end - 1]);
      if (lines.back().width + whole > width && !lines.back().pieces.empty()) {
        lines.emplace_back();
      }
      for (; i < end; ++i) {
        if (whole <= width) {
          add(lines.back(), words[i], WidthOf(words[i]));
          continue;
        }
        // Longer than a line, such as an address.
        const std::string& text = words[i].text;
        for (std::size_t at = 0; at < text.size();) {
          Piece letter = words[i];
          letter.text = text.substr(at, LetterSize(text, at));
          at += letter.text.size();
          const double size = WidthOf(letter);
          if (lines.back().width + size > width && letter.text != " " &&
              !lines.back().pieces.empty()) {
            lines.emplace_back();
          }
          add(lines.back(), std::move(letter), size);
        }
      }
    }
    if (lines.size() > 1 && lines.back().pieces.empty()) lines.pop_back();
    return lines;
  }

  // Draws a line of text at a baseline.
  void Draw(Page& page, const Line& line, double x, double y, bool again) {
    for (const Piece& piece : line.pieces) {
      const Style& style = piece.style;
      const double visible = Visible(piece);
      Json item = {{"kind", "text"},
                   {"text", piece.text},
                   {"x", x},
                   {"y", y},
                   {"style", style.face},
                   {"size", style.size},
                   {"colour", style.colour}};
      if (!again) item["part"] = piece.part;
      page.items.push_back(std::move(item));
      if ((style.face & MANDUA_PDF_CODE) != 0 && visible > 0) {
        page.under.push_back({{"kind", "box"},
                              {"at", At(x - 1.5, y - style.size * 0.98,
                                        visible + 3, style.size * 1.32)},
                              {"colour", kRaised},
                              {"radius", 2.5}});
      }
      if (style.strike && visible > 0) {
        page.over.push_back(
            {{"kind", "box"},
             {"at", At(x, y - style.size * 0.33, visible, style.size * 0.065)},
             {"colour", style.colour}});
      }
      if (!style.link.empty() && !again && visible > 0) {
        page.items.push_back(
            {{"kind", "link"},
             {"address", style.link},
             {"alt", style.link},
             {"at", At(x, y - style.size, visible, style.size * 1.3)},
             {"part", piece.part}});
      }
      x += WidthOf(piece);
    }
  }

  // Makes a row for each line of text.
  void LayLines(const std::vector<Piece>& pieces, const Place& place,
                Rows& rows, double leading) {
    const std::size_t from = rows.size();
    for (Line& line : Fill(pieces, place.width)) {
      Row row;
      row.height = leading;
      row.backdrops = place.backdrops;
      const double baseline = leading / 2 + place.style.size * 0.36;
      row.draw = [this, line = std::move(line), x = place.x, baseline](
                     Page& page, double top, bool again) {
        Draw(page, line, x, top + baseline, again);
      };
      rows.push_back(std::move(row));
    }
    KeepPairs(rows, from);
  }

  // Text, with its pictures apart.
  void LayText(const std::vector<Span>& spans, const Place& place, Rows& rows,
               Json& structure) {
    std::vector<Span> text;
    bool first = true;
    const auto add = [&](const std::function<void()>& lay) {
      const std::size_t from = rows.size();
      lay();
      if (rows.size() > from && !first) rows[from].before = Gap();
      if (rows.size() > from) first = false;
    };
    const auto end = [&] {
      while (!text.empty() && Blank(text.back())) text.pop_back();
      while (!text.empty() && Blank(text.front())) text.erase(text.begin());
      if (text.empty()) return;
      add([&] {
        Json node = Node("paragraph");
        LayLines(PiecesOf(text, place.style, node["has"]), place, rows,
                 Leading(place.style));
        structure.push_back(std::move(node));
      });
      text.clear();
    };
    for (const Span& span : spans) {
      const auto file = span.image.empty() ? std::nullopt : Picture(span.image);
      if (!file) {
        text.push_back(span);
        continue;
      }
      end();
      add([&] {
        LayFigure(*file, span.text, 0, place, rows, structure);
      });
    }
    end();
  }

  static bool Blank(const Span& span) {
    return span.line_break ||
           (span.image.empty() &&
            span.text.find_first_not_of(' ') == std::string::npos);
  }

  struct Found {
    std::size_t file = 0;
    double width = 0;
    double height = 0;
    bool drawing = false;
  };

  // Finds a picture of the notes, in points.
  std::optional<Found> Picture(const std::string& target) {
    const auto relative = markdown::LinkedPath(source_.id, target);
    if (!relative) return std::nullopt;
    const auto known = pictures_.find(*relative);
    if (known != pictures_.end()) return known->second;
    const auto path = source_.root / PathFromUtf8(*relative);
    std::error_code ignored;
    std::optional<Found> found;
    if (std::filesystem::is_regular_file(path, ignored) &&
        std::filesystem::file_size(path, ignored) <= kLargestPicture) {
      auto bytes = ReadBytes(path);
      if (const auto extent = engine_.Extent(bytes)) {
        const auto start = bytes.find_first_not_of(" \t\r\n\xef\xbb\xbf");
        const bool drawing = start != std::string::npos && bytes[start] == '<';
        files_.push_back(std::move(bytes));
        found = Found{files_.size() - 1, extent->first * kPointsPerPixel,
                      extent->second * kPointsPerPixel, drawing};
      }
    }
    if (!found) problems_.push_back(Tr("{0} could not be shown", *relative));
    return pictures_[*relative] = found;
  }

  void LayFigure(const Found& found, const std::string& alt, double scale,
                 const Place& place, Rows& rows, Json& structure) {
    const double most = (bottom_ - top_) * kTallest;
    double fit = scale > 0 ? scale : 1;
    fit = std::min({fit, place.width / found.width, most / found.height});
    const double width = found.width * fit;
    const double height = found.height * fit;
    const int part = NewPart();
    Json node = Node("figure");
    node["alt"] = alt.empty() ? Tr("Picture") : alt;
    node["has"].push_back(part);
    structure.push_back(std::move(node));
    // Somewhat more than text has around it.
    const double room = Gap() * 0.4;
    Row row;
    row.height = height + 2 * room;
    row.backdrops = place.backdrops;
    row.draw = [=, x = place.x + (place.width - width) / 2](
                   Page& page, double top, bool /*again*/) {
      page.items.push_back({{"kind", found.drawing ? "drawing" : "picture"},
                            {"file", found.file},
                            {"at", At(x, top + room, width, height)},
                            {"part", part}});
    };
    rows.push_back(std::move(row));
  }

  void LayDiagram(const Block& block, const Place& place, Rows& rows,
                  Json& structure) {
    const std::string source = markdown::CodeOf(block);
    const DiagramColours colours = {"#ffffff", kRaised, accent_, kMuted, kText};
    const auto drawing = diagrams_.Vector(source, colours);
    std::string problem = drawing->problem;
    if (problem.empty()) {
      if (const auto extent = engine_.Extent(drawing->content)) {
        files_.push_back(drawing->content);
        const Found found{files_.size() - 1, extent->first, extent->second,
                          true};
        return LayFigure(found, Tr("Diagram") + ": " + source,
                         format_.text_size / kDiagramText, place, rows,
                         structure);
      }
      problem = Tr("This diagram cannot be drawn");
    }
    problems_.push_back(problem);
    LayCode(block.language, source, place, rows, structure);
    Place below = place;
    below.style.colour = kMuted;
    below.style.size *= 0.9;
    rows.back().with_next = true;
    const std::size_t from = rows.size();
    Span span;
    span.text = problem;
    LayText({span}, below, rows, structure);
    rows[from].before = format_.text_size * 0.3;
  }

  void LayHeading(const Block& block, const Place& place, Rows& rows,
                  Json& structure) {
    constexpr std::array sizes = {2.0, 1.5, 1.22, 1.08, 1.0, 1.0};
    const auto level = static_cast<std::size_t>(std::clamp(block.level, 1, 6));
    Place mine = place;
    mine.style.size *= sizes.at(level - 1);
    mine.style.face |= MANDUA_PDF_BOLD;
    mine.style.colour = kBright;
    std::string title;
    for (const Span& span : block.spans) {
      title += span.line_break ? " " : span.text;
    }
    Json node = Node("heading");
    node["kind"] = "heading" + std::to_string(level);
    node["alt"] = title;
    const std::size_t from = rows.size();
    LayLines(PiecesOf(block.spans, mine.style, node["has"]), mine, rows,
             mine.style.size * 1.25);
    for (std::size_t i = from; i < rows.size(); ++i) rows[i].with_next = true;
    if (rows.size() > from && !title.empty()) {
      rows[from].level = static_cast<int>(level);
      rows[from].title = title;
    }
    structure.push_back(std::move(node));
  }

  void LayRule(const Place& place, Rows& rows) {
    Row row;
    row.before = Gap() * 1.4;
    row.height = Gap();
    row.with_next = !rows.empty() && rows.back().with_next;
    row.backdrops = place.backdrops;
    row.draw = [place](Page& page, double top, bool /*again*/) {
      page.items.push_back({{"kind", "box"},
                            {"at", At(place.x, top, place.width, 0.75)},
                            {"colour", kBorder}});
    };
    rows.push_back(std::move(row));
  }

  // The place of what is inside something. The deepest ones are not indented
  // further, so that there is room for words.
  Place Indented(const Place& place, double indent) const {
    const double least = std::min(place.style.size * 7, (right_ - left_) * 0.6);
    const double edge = place.x + place.width;
    Place inside = place;
    inside.x =
        std::max(std::min(place.x + indent, edge - least), left_ + indent);
    inside.width = edge - inside.x;
    return inside;
  }

  void LayQuote(const Block& block, const Place& place, Rows& rows,
                Json& structure) {
    const double indent = format_.text_size * 1.2;
    Place inside = Indented(place, indent);
    inside.style.colour = kMuted;
    inside.backdrops.push_back(
        {++backdrops_, inside.x - indent, 2.25, accent_, 0});
    Json node = Node("quote");
    LayText(block.spans, inside, rows, node["has"]);
    Lay(block.children, inside, rows, node["has"]);
    structure.push_back(std::move(node));
  }

  void LayCode(std::string_view language, const std::string& code,
               const Place& place, Rows& rows, Json& structure) {
    const double padding = format_.text_size * 0.9;
    Style style = usual_;
    style.face = MANDUA_PDF_CODE;
    style.size = format_.text_size * 0.86;
    style.colour = kText;
    const double leading = style.size * 1.5;
    const double width = place.width - 2 * padding;
    const int part = NewPart();
    Json node = Node("code");
    node["has"].push_back(part);
    Json paragraph = Node("paragraph");
    paragraph["has"].push_back(std::move(node));
    structure.push_back(std::move(paragraph));
    auto backdrops = place.backdrops;
    backdrops.push_back(
        {++backdrops_, place.x, place.width, kRaised, format_.text_size / 3});
    const std::size_t from = rows.size();
    const double baseline = leading / 2 + style.size * 0.35;
    // The rest of a line that wraps begins again as what it was.
    const std::string plain = Plain(code);
    const auto runs = markdown::ColourCode(language, plain);
    std::size_t next = 0;
    const auto add = [&](std::size_t begin, std::size_t end, bool ends,
                         bool continued) {
      std::vector<Piece> pieces;
      while (begin < end) {
        while (next < runs.size() && runs[next].end <= begin) ++next;
        const bool inside = next < runs.size() && runs[next].begin <= begin;
        const auto stop = std::min(end, next == runs.size() ? end
                                        : inside            ? runs[next].end
                                                            : runs[next].begin);
        pieces.push_back(
            {plain.substr(begin, stop - begin),
             InkOn(style, inside ? runs[next].ink : markdown::Ink::kPlain)});
        begin = stop;
      }
      // The space tells its last word from the first one of the next line.
      if (ends) pieces.push_back({" ", style});
      Row row;
      row.height = leading;
      row.backdrops = backdrops;
      row.draw = [=, this, x = place.x + padding, pieces = std::move(pieces)](
                     Page& page, double top, bool /*again*/) {
        double at = x;
        for (const Piece& piece : pieces) {
          page.items.push_back({{"kind", "text"},
                                {"text", piece.text},
                                {"x", at},
                                {"y", top + baseline},
                                {"style", piece.style.face},
                                {"size", piece.style.size},
                                {"colour", piece.style.colour},
                                {"part", part}});
          at += engine_.Width(piece.text, piece.style);
        }
        if (!continued) return;
        // An arrow that turns, where the rest of a line goes on.
        const double size = style.size;
        const double right = x - padding * 0.25;
        const double middle = top + leading / 2;
        const double left = right - size * 0.42;
        const auto stroke = [&](Json points) {
          page.over.push_back({{"kind", "stroke"},
                               {"points", std::move(points)},
                               {"line", size * 0.07},
                               {"colour", kMuted}});
        };
        stroke({{left, middle - size * 0.3}, {left, middle}, {right, middle}});
        stroke({{right - size * 0.15, middle - size * 0.15},
                {right, middle},
                {right - size * 0.15, middle + size * 0.15}});
      };
      rows.push_back(std::move(row));
    };
    for (std::size_t start = 0; start <= plain.size();) {
      const auto end = std::min(plain.find('\n', start), plain.size());
      AddCodeLine(plain, start, end, style, width, add);
      start = end + 1;
    }
    Row& first = rows[from];
    const double room = padding * 0.7;
    first.height += room;
    first.draw = [draw = std::move(first.draw), room](Page& page, double top,
                                                      bool again) {
      draw(page, top + room, again);
    };
    rows.back().height += room;
    KeepPairs(rows, from);
  }

  // How a piece of a program looks, also without colours.
  static Style InkOn(Style style, markdown::Ink ink) {
    switch (ink) {
      case markdown::Ink::kKeyword:
        style.face |= MANDUA_PDF_BOLD;
        style.colour = kKeyword;
        break;
      case markdown::Ink::kString:
        style.colour = kCode;
        break;
      case markdown::Ink::kNumber:
        style.colour = kNumber;
        break;
      case markdown::Ink::kComment:
        style.face |= MANDUA_PDF_ITALIC;
        style.colour = kMuted;
        break;
      case markdown::Ink::kPlain:
        break;
    }
    return style;
  }

  // Splits a line of code, after a space if there is one near the end.
  template <typename Add>
  void AddCodeLine(const std::string& code, std::size_t start, std::size_t end,
                   const Style& style, double width, const Add& add) {
    bool continued = false;
    while (true) {
      double used = 0;
      std::size_t at = start;
      std::size_t space = start;
      while (at < end) {
        const std::size_t size = LetterSize(code, at);
        used += engine_.Width(code.substr(at, size), style);
        if (used > width && at > start) break;
        at += size;
        if (code[at - 1] == ' ') space = at;
      }
      if (at < end && space > start + (at - start) * 2 / 3) at = space;
      const bool ends = at >= end;
      add(start, at, ends, continued);
      if (ends) return;
      start = at;
      continued = true;
    }
  }

  // With spaces instead of tabs, and nothing that cannot be seen.
  static std::string Plain(const std::string& code) {
    std::string out;
    std::size_t column = 0;
    for (const char c : code) {
      if (c == '\n') {
        out += c;
        column = 0;
      } else if (c == '\t') {
        const std::size_t size = 4 - column % 4;
        out.append(size, ' ');
        column += size;
      } else if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) {
        out += c;
        if ((static_cast<unsigned char>(c) & 0xc0U) != 0x80) ++column;
      }
    }
    return out;
  }

  void LayList(const Block& list, const Place& place, Rows& rows,
               Json& structure) {
    const double size = place.style.size;
    int number = list.level;
    double indent = size * 1.7;
    for (std::size_t i = 0; list.ordered && i < list.children.size(); ++i) {
      const auto words = std::to_string(number + static_cast<int>(i)) + ".";
      indent = std::max(indent, engine_.Width(words, place.style) + size * 0.6);
    }
    Json node = Node(list.ordered ? "numbers" : "list");
    bool any = false;
    for (const Block& item : list.children) {
      const int part = NewPart();
      Json label = Node("label");
      label["has"].push_back(part);
      if (item.task) label["alt"] = *item.task ? Tr("Done") : Tr("To do");
      Json body = Node("body");
      const Place inside = Indented(place, indent);
      const std::size_t from = rows.size();
      LayText(item.spans, inside, rows, body["has"]);
      const bool text = rows.size() > from;
      const std::size_t nested = rows.size();
      Lay(item.children, inside, rows, body["has"], /*tight=*/true);
      if (text && rows.size() > nested) rows[nested].before = size * 0.2;
      if (rows.size() == from) {
        Row empty;
        empty.height = Leading(place.style);
        empty.backdrops = place.backdrops;
        rows.push_back(std::move(empty));
      }
      if (any) rows[from].before = std::max(rows[from].before, size * 0.2);
      any = true;
      const std::string words = std::to_string(number++) + ".";
      Place mark = place;
      mark.x = inside.x - indent;
      Mark(rows[from], item, list.ordered ? words : "", mark, indent, part);
      Json entry = Node("item");
      entry["has"].push_back(std::move(label));
      entry["has"].push_back(std::move(body));
      node["has"].push_back(std::move(entry));
    }
    structure.push_back(std::move(node));
  }

  // Adds to a row the mark of the item that begins there.
  void Mark(Row& row, const Block& item, const std::string& number,
            const Place& place, double indent, int part) {
    const Style style = place.style;
    const double leading = Leading(style);
    const double width = engine_.Width(number, style);
    row.draw = [=, this, draw = std::move(row.draw), task = item.task](
                   Page& page, double top, bool again) {
      const double middle = top + leading / 2;
      const double size = style.size;
      const double x = place.x;
      if (task) {
        const double side = size * 0.92;
        Json box = {{"kind", "box"},
                    {"at", At(x + size * 0.2, middle - side / 2, side, side)},
                    {"radius", side * 0.22},
                    {"colour", *task ? accent_ : kMuted},
                    {"part", part}};
        if (!*task) box["line"] = 0.9;
        page.items.push_back(std::move(box));
        if (*task) {
          const double left = x + size * 0.2;
          page.items.push_back({{"kind", "stroke"},
                                {"points",
                                 {{left + side * 0.24, middle + side * 0.02},
                                  {left + side * 0.43, middle + side * 0.21},
                                  {left + side * 0.77, middle - side * 0.2}}},
                                {"line", side * 0.13},
                                {"colour", "#ffffff"},
                                {"part", part}});
        }
      } else {
        const bool bullet = number.empty();
        page.items.push_back(
            {{"kind", "text"},
             {"text", (bullet ? "•" : number) + " "},
             {"x", bullet ? x + size * 0.45 : x + indent - size * 0.5 - width},
             {"y", middle + size * 0.36},
             {"style", style.face},
             {"size", size},
             {"colour", accent_},
             {"part", part}});
      }
      if (draw) draw(page, top, again);
    };
  }

  // A cell of a table, without a place yet.
  struct Cell {
    markdown::Side side = markdown::Side::kLeft;
    std::vector<Piece> pieces;
    std::vector<Line> lines;
  };

  void LayTable(const Block& table, const Place& place, Rows& rows,
                Json& structure) {
    std::size_t columns = 0;
    for (const Block& row : table.children) {
      columns = std::max(columns, row.children.size());
    }
    if (columns == 0) return;
    const double padding = format_.text_size * 0.55;
    Json node = Node("table");
    std::vector<std::vector<Cell>> cells;
    std::vector<double> least(columns, 0);
    std::vector<double> most(columns, 0);
    for (const Block& row : table.children) {
      Json line = Node("row");
      cells.emplace_back();
      for (std::size_t i = 0; i < row.children.size(); ++i) {
        Json cell = Node(row.header ? "header" : "cell");
        Style style = place.style;
        style.size *= 0.95;
        if (row.header) style.face |= MANDUA_PDF_BOLD;
        auto pieces = PiecesOf(row.children[i].spans, style, cell["has"]);
        double width = 0;
        for (const Piece& word : Words(pieces)) {
          least[i] = std::max(least[i], Visible(word));
          width = word.line_break ? 0 : width + WidthOf(word);
          most[i] = std::max(most[i], width);
        }
        cells.back().push_back({row.children[i].side, std::move(pieces), {}});
        line["has"].push_back(std::move(cell));
      }
      node["has"].push_back(std::move(line));
    }
    structure.push_back(std::move(node));
    const auto widths =
        Columns(least, most, place.width, 2 * padding, format_.text_size);
    auto header = std::make_shared<Rows>();
    bool first = true;
    for (std::size_t i = 0; i < cells.size(); ++i) {
      const bool names = table.children[i].header;
      Rows made = LayCells(cells[i], widths, place, padding, names, first);
      first = false;
      if (names) {
        for (Row& row : made) {
          row.with_next = true;
          header->push_back(row);
        }
        // One that takes much of the page is not worth it.
        double height = 0;
        for (const Row& row : *header) height += row.height;
        if (height > (bottom_ - top_) / 3) header->clear();
      } else if (!header->empty()) {
        for (Row& row : made) row.header = header;
      }
      std::move(made.begin(), made.end(), std::back_inserter(rows));
    }
  }

  // Shares out the width, so that what is short stays on one line.
  static std::vector<double> Columns(const std::vector<double>& least,
                                     const std::vector<double>& most,
                                     double width, double padding,
                                     double size) {
    const auto count = static_cast<double>(least.size());
    const double room = std::max(width - padding * count, count);
    std::vector<double> widths = markdown::ShareColumns(least, most, room);
    for (double& one : widths) {
      // A little more, as the parts of a line are not measured together.
      one = std::max(one + 0.5, std::min(size, room / count)) + padding;
    }
    double total = 0;
    for (const double one : widths) total += one;
    if (total > width) {
      for (double& one : widths) one *= width / total;
    }
    return widths;
  }

  Rows LayCells(std::vector<Cell>& cells, const std::vector<double>& widths,
                const Place& place, double padding, bool names, bool first) {
    const double leading = place.style.size * 0.95 * 1.35;
    std::size_t count = 1;
    for (std::size_t i = 0; i < cells.size(); ++i) {
      cells[i].lines = Fill(cells[i].pieces, widths[i] - 2 * padding);
      count = std::max(count, cells[i].lines.size());
    }
    const double room = padding * 0.6;
    const double height = static_cast<double>(count) * leading + 2 * room;
    // Only one that fills a page is split.
    const bool split = height > (bottom_ - top_) * kTallest;
    double width = 0;
    for (const double one : widths) width += one;
    Rows rows;
    const auto shared = std::make_shared<const std::vector<Cell>>(cells);
    const std::size_t step = split ? 1 : count;
    for (std::size_t from = 0; from < count; from += step) {
      const bool begins = from == 0;
      const bool ends = from + step >= count;
      const double above = begins ? room : 0;
      Row row;
      row.height =
          static_cast<double>(step) * leading + above + (ends ? room : 0);
      row.backdrops = place.backdrops;
      row.draw = [=, this, tall = row.height](Page& page, double top,
                                              bool again) {
        if (names) {
          page.under.push_back({{"kind", "box"},
                                {"at", At(place.x, top, width, tall)},
                                {"colour", kRaised}});
        }
        const auto line = [&](double x, double y, double w, double h) {
          page.over.push_back(
              {{"kind", "box"}, {"at", At(x, y, w, h)}, {"colour", kBorder}});
        };
        if (first || again) line(place.x, top, width + 0.6, 0.6);
        if (ends) line(place.x, top + tall, width + 0.6, 0.6);
        double x = place.x;
        line(x, top, 0.6, tall);
        for (std::size_t i = 0; i < widths.size(); ++i) {
          for (std::size_t j = from; i < shared->size() && j < from + step;
               ++j) {
            const auto& lines = (*shared)[i].lines;
            if (j >= lines.size()) break;
            const double y = top + above +
                             static_cast<double>(j - from) * leading +
                             leading / 2 + place.style.size * 0.34;
            const auto side = (*shared)[i].side;
            const double free = widths[i] - 2 * padding - Extent(lines[j]);
            const double indent = side == markdown::Side::kRight    ? free
                                  : side == markdown::Side::kCentre ? free / 2
                                                                    : 0;
            Draw(page, lines[j], x + padding + std::max(indent, 0.0), y, again);
          }
          x += widths[i];
          line(x, top, 0.6, tall);
        }
      };
      rows.push_back(std::move(row));
    }
    if (split) KeepPairs(rows, 0);
    return rows;
  }

  // Puts rows on pages, with those that go together on the same one.
  void Paginate(const Rows& rows) {
    double top = top_;
    // Backdrops that go on, with where they began.
    std::vector<std::pair<Backdrop, double>> open;
    // Room that code has above and below where a page ends.
    const double bleed = format_.text_size * 0.4;
    const auto close = [&](std::size_t keep, double end, bool goes_on = false) {
      while (open.size() > keep) {
        auto [backdrop, start] = open.back();
        const bool wide = backdrop.radius > 0;
        if (wide && goes_on_[backdrop.id]) start -= bleed;
        goes_on_[backdrop.id] = goes_on;
        // Wide ones first, as others can be on them.
        auto& under = pages_.back().under;
        under.insert(
            under.begin(),
            Json{{"kind", "box"},
                 {"at", At(backdrop.x, start, backdrop.width, end - start)},
                 {"colour", backdrop.colour},
                 {"radius", backdrop.radius}});
        open.pop_back();
      }
    };
    const auto turn = [&] {
      close(0, top, /*goes_on=*/true);
      pages_.emplace_back();
      top = top_;
    };
    const auto put = [&](const Row& row, bool again) {
      const double before = top > top_ ? row.before : 0;
      std::size_t same = 0;
      while (same < open.size() && same < row.backdrops.size() &&
             open[same].first.id == row.backdrops[same].id) {
        ++same;
      }
      close(same, top);
      top += before;
      for (; same < row.backdrops.size(); ++same) {
        open.emplace_back(row.backdrops[same], top);
      }
      if (!row.title.empty()) {
        headings_.push_back({row.level, row.title, pages_.size() - 1, top});
      }
      if (row.draw) row.draw(pages_.back(), top, again);
      top += row.height;
    };
    for (std::size_t i = 0; i < rows.size();) {
      const std::size_t begin = i;
      std::size_t end = i;
      double height = rows[i].height;
      while (rows[end].with_next) {
        ++end;
        height += rows[end].before + rows[end].height;
      }
      ++end;
      const auto starts = [&](const Row& row) {
        if (top == top_ || !row.header) return;
        turn();
        for (const Row& one : *row.header) put(one, true);
      };
      if (top > top_ && top + rows[i].before + height > bottom_ + 0.01) {
        rows[i].header ? starts(rows[i]) : turn();
      }
      // More than a page goes together, such as many headings: it is split
      // anyway, but the last ones stay with what follows them.
      const bool split = height > bottom_ - top_;
      for (; i < end; ++i) {
        height -= i == begin ? 0 : rows[i - 1].height + rows[i].before;
        const double rest =
            split && rows[i].level > 0 && height <= bottom_ - top_
                ? height
                : rows[i].height;
        if (top > top_ && top + rows[i].before + rest > bottom_ + 0.01) {
          rows[i].header ? starts(rows[i]) : turn();
        }
        put(rows[i], false);
      }
    }
    close(0, top);
  }

  // Adds pages at the beginning, with where each heading is.
  void AddContents() {
    auto body = std::move(pages_);
    const auto headings = std::move(headings_);
    pages_.clear();
    headings_.clear();
    // The numbers depend on how many pages this takes, and not the other way.
    const auto lay = [&](std::size_t before, Json& structure) {
      Rows rows;
      Block title;
      title.kind = Kind::kHeading;
      title.level = 1;
      Span span;
      span.text = Tr("Contents");
      title.spans.push_back(span);
      Json ignored = Json::array();
      LayHeading(title, {left_, right_ - left_, usual_, {}}, rows, structure);
      rows.front().title.clear();
      Json list = Node("contents");
      int highest = 6;
      for (const Heading& one : headings) {
        highest = std::min(highest, one.level);
      }
      for (const Heading& one : headings) {
        AddEntry(one, before, one.level - highest, rows, list["has"]);
      }
      structure.push_back(std::move(list));
      rows.back().with_next = false;
      pages_.emplace_back();
      Paginate(rows);
    };
    const int parts = parts_;
    Json trial = Json::array();
    lay(0, trial);
    const std::size_t count = pages_.size();
    pages_.clear();
    parts_ = parts;
    Json structure = Json::array();
    lay(count, structure);
    std::move(body.begin(), body.end(), std::back_inserter(pages_));
    for (auto& node : structure_) structure.push_back(std::move(node));
    structure_ = std::move(structure);
    headings_ = headings;
    for (Heading& one : headings_) one.page += count;
  }

  void AddEntry(const Heading& heading, std::size_t before, int depth,
                Rows& rows, Json& structure) {
    const double indent = format_.text_size * 1.3 * depth;
    const double numbers = format_.text_size * 3;
    Place place{left_ + indent, right_ - left_ - indent - numbers, usual_, {}};
    if (depth == 0) place.style.face |= MANDUA_PDF_BOLD;
    Span span;
    span.text = heading.title;
    Json entry = Node("entry");
    Json link = Node("link");
    const std::size_t from = rows.size();
    const auto pieces = PiecesOf({span}, place.style, link["has"]);
    const int part = pieces.front().part;
    LayLines(pieces, place, rows, Leading(place.style));
    KeepTogether(rows, from);
    if (depth == 0) rows[from].before = format_.text_size * 0.4;
    const std::string number = std::to_string(heading.page + before + 1);
    Row& last = rows.back();
    last.draw = [=, this, draw = std::move(last.draw)](Page& page, double top,
                                                       bool again) {
      draw(page, top, again);
      const double leading = Leading(place.style);
      page.items.push_back(
          {{"kind", "text"},
           {"text", " " + number},
           {"x", right_ - engine_.Width(" " + number, place.style)},
           {"y", top + leading / 2 + place.style.size * 0.36},
           {"style", place.style.face},
           {"size", place.style.size},
           {"colour", kText},
           {"part", part}});
      page.items.push_back({{"kind", "link"},
                            {"page", heading.page + before},
                            {"y", std::max(heading.top - 12, 0.0)},
                            {"alt", heading.title},
                            {"at", At(place.x, top, right_ - place.x, leading)},
                            {"part", part}});
    };
    entry["has"].push_back(std::move(link));
    structure.push_back(std::move(entry));
  }

  // Adds what goes above or below the text of a page.
  void Decorate(Page& page, const std::string& wanted, int number, double y) {
    Style style = usual_;
    style.size = std::max(format_.text_size * 0.8, 6.0);
    style.colour = kMuted;
    std::string text = Filled(wanted, title_, number, pages_.size());
    double width = engine_.Width(text, style);
    const double most = right_ - left_;
    if (width > most) {
      while (!text.empty() && engine_.Width(text + "…", style) > most) {
        std::size_t cut = text.size() - 1;
        while (cut > 0 &&
               (static_cast<unsigned char>(text[cut]) & 0xc0U) == 0x80) {
          --cut;
        }
        text.resize(cut);
      }
      text += "…";
      width = engine_.Width(text, style);
    }
    if (text.empty()) return;
    page.over.push_back({{"kind", "text"},
                         {"text", text},
                         {"x", left_ + (most - width) / 2},
                         {"y", y},
                         {"style", 0},
                         {"size", style.size},
                         {"colour", style.colour}});
  }

  Document Written() {
    Document document;
    const std::string footer = format_.footer      ? *format_.footer
                               : pages_.size() > 1 ? kPageNumbers
                                                   : "";
    Json pages = Json::array();
    int number = 0;
    for (Page& page : pages_) {
      ++number;
      Decorate(page, format_.header, number, top_ * 0.55);
      Decorate(page, footer, number, bottom_ + (page_height_ - bottom_) * 0.55);
      Json items = std::move(page.under);
      for (auto* part : {&page.items, &page.over}) {
        for (auto& item : *part) items.push_back(std::move(item));
      }
      pages.push_back({{"width", page_width_},
                       {"height", page_height_},
                       {"items", std::move(items)}});
    }
    Json outline = Json::array();
    for (const Heading& heading : headings_) {
      outline.push_back({{"level", heading.level},
                         {"text", heading.title},
                         {"page", heading.page},
                         {"y", std::max(heading.top - 12, 0.0)}});
    }
    document.pages = static_cast<int>(pages_.size());
    document.bytes =
        engine_.Write({{"title", title_},
                       {"lang", Spoken() == Language::kSpanish ? "es" : "en"},
                       {"pages", std::move(pages)},
                       {"outline", std::move(outline)},
                       {"structure", std::move(structure_)}},
                      files_);
    if (const auto missing = engine_.Missing(); !missing.empty()) {
      problems_.push_back(Tr("No font has these letters: {0}", missing));
    }
    document.problems = std::move(problems_);
    return document;
  }

  Engine& engine_;
  Diagrams& diagrams_;
  const Source& source_;
  const Format& format_;
  const std::string title_;
  double page_width_ = 0;
  double page_height_ = 0;
  // Edges of the text.
  double left_ = 0;
  double right_ = 0;
  double top_ = 0;
  double bottom_ = 0;
  std::string accent_;
  Style usual_;
  int parts_ = 0;
  int backdrops_ = 0;
  // Whether each backdrop began on an earlier page.
  std::map<int, bool> goes_on_;
  Json structure_ = Json::array();
  std::vector<Page> pages_;
  std::vector<Heading> headings_;
  std::vector<std::string> files_;
  std::map<std::string, std::optional<Found>> pictures_;
  std::vector<std::string> problems_;
};

}  // namespace

Exporter::Exporter(std::vector<std::filesystem::path> fonts)
    : fonts_(std::move(fonts)), diagrams_([this] {
        // Those of code are not for diagrams.
        std::vector<std::filesystem::path> text;
        for (const auto& font : fonts_) {
          if (font.filename().string().find("Mono") == std::string::npos) {
            text.push_back(font);
          }
        }
        return text;
      }()) {}

Exporter::~Exporter() = default;

Document Exporter::Export(const Source& source, const Format& format) {
  if (!IsValidUtf8(source.text)) {
    throw std::runtime_error(Tr("This file is not UTF-8 text"));
  }
  if (!engine_ || !engine_->Has(format.font, format.code_font)) {
    engine_ = std::make_unique<Engine>(fonts_, format.font, format.code_font);
  }
  return Layout<Engine>(*engine_, diagrams_, source, format).Make();
}

}  // namespace mandua::pdf
