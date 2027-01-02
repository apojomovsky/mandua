#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/code.h"

namespace mandua::markdown {

/** @brief A run of text with one formatting. */
struct Span {
  /** @brief Visible text; the description of an image. */
  std::string text;
  /** @brief Strong emphasis. */
  bool bold = false;
  /** @brief Emphasis. */
  bool italic = false;
  /** @brief Struck through, as the text of a finished task also is. */
  bool strike = false;
  /** @brief Whether it is the text of a finished task. */
  bool done = false;
  /** @brief Inline code. */
  bool code = false;
  /** @brief What it is of a program, in a code block that says its language. */
  Ink ink = Ink::kPlain;
  /** @brief Link target, when part of a link. */
  std::string link;
  /** @brief Whether `link` is the target of a `[[wiki link]]`. */
  bool wiki = false;
  /** @brief Whether that leads to no note. See MarkMissing. */
  bool missing = false;
  /** @brief Image source, when an image. */
  std::string image;
  /** @brief A line break, without text. */
  bool line_break = false;
};

/** @brief What a Block is. */
enum class Kind {
  /** @brief Running text. */
  kParagraph,
  /** @brief Heading of `level` 1 to 6. */
  kHeading,
  /** @brief Code block, verbatim. Its spans only differ in their ink. */
  kCode,
  /** @brief Block quote. */
  kQuote,
  /** @brief List of items. */
  kList,
  /** @brief List item. */
  kItem,
  /** @brief Horizontal rule. */
  kRule,
  /** @brief Table of rows. */
  kTable,
  /** @brief Table row of cells. */
  kRow,
  /** @brief Table cell. */
  kCell,
};

/** @brief Where text goes in its place. */
enum class Side : std::uint8_t { kLeft, kCentre, kRight };

/** @brief One element of a document. */
struct Block {
  /** @brief Type of element. */
  Kind kind = Kind::kParagraph;
  /** @brief Heading level, or first number of an ordered list. */
  int level = 0;
  /** @brief Language of a code block, if it says so. */
  std::string language;
  /** @brief Whether a list is numbered. */
  bool ordered = false;
  /** @brief Side of a table cell where its text goes, if it says so. */
  Side side = Side::kLeft;
  /** @brief Whether this is a header row. */
  bool header = false;
  /** @brief Whether a task item is done; empty for other blocks. */
  std::optional<bool> task;
  /** @brief Byte of the note where its text begins, if it has any. */
  std::optional<std::size_t> begin;
  /** @brief Inline content. */
  std::vector<Span> spans;
  /** @brief Nested blocks, which follow `spans`. */
  std::vector<Block> children;
};

/** @brief Deepest nesting of blocks; anything deeper is flattened. */
inline constexpr int kMaxDepth = 32;

/** @brief Reads Markdown.
 * @param source Note contents. Raw HTML is treated as text.
 * @return Top-level blocks.
 */
[[nodiscard]] std::vector<Block> Parse(std::string_view source);

/** @brief Marks the wiki links that lead to no note.
 * @param blocks Parsed note.
 * @param targets Their targets, as Workspace::MissingLinks gives them.
 */
void MarkMissing(std::vector<Block>& blocks,
                 const std::set<std::string>& targets);

/** @brief Tells whether an element is a diagram.
 * @param block Element of a note.
 * @return Whether it is a code block marked `mermaid`.
 */
[[nodiscard]] bool IsDiagram(const Block& block);

/** @brief Lists the diagrams of a note.
 * @param blocks Parsed note.
 * @return Their Mermaid sources, in order.
 */
[[nodiscard]] std::vector<std::string> DiagramsIn(
    const std::vector<Block>& blocks);

/** @brief Gets the contents of a code block.
 * @param block Code block.
 * @return Text between its fences.
 */
[[nodiscard]] std::string CodeOf(const Block& block);

/** @brief Finds a heading, as a link to it names it.
 *
 * Case, accents, spaces and punctuation do not count, so that `My heading!` and
 * `my-heading` are the same.
 * @param source Note contents.
 * @param heading Its text.
 * @return Byte where its line begins, the first if there are several.
 */
[[nodiscard]] std::optional<std::size_t> FindHeading(std::string_view source,
                                                     std::string_view heading);

/** @brief Where a link leads. */
struct Link {
  /** @brief Its target, as written. */
  std::string target;
  /** @brief Whether it is that of a `[[wiki link]]`. */
  bool wiki = false;
};

/** @brief Finds the link around a place, ignoring code: between brackets, or an
 * address alone.
 * @param source Note contents.
 * @param at Byte offset.
 * @return The link, or an empty optional.
 */
[[nodiscard]] std::optional<Link> LinkAt(std::string_view source,
                                         std::size_t at);

/** @brief Tells whether a browser can be given a link.
 * @param target Link as written.
 * @return True only for http and https.
 */
[[nodiscard]] bool IsWebAddress(std::string_view target);

/** @brief Gets the heading that a relative link names.
 * @param target Link as written, possibly percent-encoded.
 * @return What follows its `#`; empty if nothing does.
 */
[[nodiscard]] std::string LinkedHeading(std::string_view target);

/** @brief Finds the file a relative link or image points at.
 * @param note_id Note holding the link.
 * @param target Link as written, possibly percent-encoded.
 * @return Path below the notes directory, or an empty optional for addresses,
 *         absolute paths, hidden files and paths leaving the directory.
 */
[[nodiscard]] std::optional<std::string> LinkedPath(std::string_view note_id,
                                                    std::string_view target);

/** @brief An image that can be shown. */
struct Image {
  /** @brief Location the renderer can load. */
  std::string location;
  /** @brief Width to show it at, or 0 for its own. */
  int width = 0;
};

/** @brief A diagram that can be shown, or why not. */
struct Figure {
  /** @brief HTML that shows it; if empty, its source is shown. */
  std::string html;
  /** @brief Said below the source. */
  std::string problem;
};

/** @brief Looks of the HTML produced.
 *
 * Sizes of text are 2 for code, 3 for text and 4 to 6 for headings. The viewer
 * has to know three more tags: `<mark kind="...">` for a `bullet`, a `task`,
 * one that is `done` or a `rule`, `<place at="...">` for the byte of the note
 * shown there, and
 * `<room height="...">`. It also leaves the space above `<p>`.
 */
struct HtmlStyle {
  /** @brief Background, as `#rrggbb`. */
  std::string background = "#ffffff";
  /** @brief Text colour. */
  std::string text = "#000000";
  /** @brief Heading colour. */
  std::string bright = "#000000";
  /** @brief Quote and secondary text colour. */
  std::string muted = "#666666";
  /** @brief Marks and quote bar. */
  std::string accent = "#6d28d9";
  /** @brief Link colour. */
  std::string link = "#6d28d9";
  /** @brief Background of code blocks and header rows. */
  std::string raised = "#eeeeee";
  /** @brief Table lines. */
  std::string border = "#cccccc";
  /** @brief Inline code colour. */
  std::string code = "#8a3ffc";
  /** @brief Words of a language, in code blocks. */
  std::string code_keyword = "#2d5fae";
  /** @brief Strings, in code blocks. */
  std::string code_string = "#1f673f";
  /** @brief Numbers and constants, in code blocks. */
  std::string code_number = "#7d4a0d";
  /** @brief Column width in pixels. */
  int width = 800;
  /** @brief Room above the note in pixels. */
  int above = 0;
  /** @brief Room below the note in pixels. */
  int below = 0;
  /** @brief Measures text in pixels, to line up what follows marks. */
  std::function<int(std::string_view text)> measure;
  /** @brief Finds images; an empty optional shows the description. */
  std::function<std::optional<Image>(std::string_view source)> image;
  /** @brief Draws the source of a diagram; if empty, it is only code. */
  std::function<Figure(const std::string& source)> diagram;
};

/** @brief Renders blocks as the simple HTML of small embedded viewers.
 * @param blocks Parsed document.
 * @param style Looks.
 * @return Complete HTML page.
 */
[[nodiscard]] std::string ToHtml(const std::vector<Block>& blocks,
                                 const HtmlStyle& style);

}  // namespace mandua::markdown
