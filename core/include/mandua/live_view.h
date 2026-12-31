#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/code.h"
#include "mandua/dates.h"
#include "mandua/markdown.h"
#include "mandua/repeat.h"

namespace mandua::markdown {

/** @brief How a byte of Markdown source is shown while it is edited. */
enum class Look : std::uint8_t {
  /** @brief Running text. */
  kText,
  /** @brief Heading of level 1. */
  kHeading1,
  /** @brief Heading of level 2. */
  kHeading2,
  /** @brief Heading of level 3 to 6. */
  kHeading3,
  /** @brief Quoted, struck or completed text. */
  kMuted,
  /** @brief Inline code. */
  kCode,
  /** @brief Code block, with its fences and line ends. */
  kCodeBlock,
  /** @brief Table, best shown with aligned columns. */
  kTable,
  /** @brief Symbols that stay visible, such as those of an image. */
  kSyntax,
  /** @brief Symbols to hide unless their line is being edited. */
  kHidden,
};

/** @brief Appearance of one byte. */
struct ByteStyle {
  /** @brief Kind of content. */
  Look look = Look::kSyntax;
  /** @brief Strong emphasis. */
  bool bold = false;
  /** @brief Emphasis. */
  bool italic = false;
  /** @brief Struck through. */
  bool strike = false;
  /** @brief Part of a link. */
  bool link = false;
  /** @brief Part of a wiki link that leads to no note. See MarkMissing. */
  bool missing = false;
  /** @brief What it is of a program, in a code block that says its language. */
  Ink ink = Ink::kPlain;
};

/** @brief A symbol to draw in place of some source. */
struct Glyph {
  /** @brief What to draw. */
  enum class Kind : std::uint8_t {
    /** @brief Dot in place of a list marker. */
    kBullet,
    /** @brief Checkbox in place of `[ ]`. */
    kTask,
    /** @brief Vertical bar in place of `>`. */
    kQuote,
    /** @brief Horizontal line in place of a rule. */
    kRule,
  };
  /** @brief What to draw. */
  Kind kind;
  /** @brief Where the source it stands for starts. */
  std::size_t begin;
  /** @brief Just past that source. */
  std::size_t end;
  /** @brief Start of the list marker that a checkbox also replaces, or
   * `begin`. */
  std::size_t lead;
  /** @brief Whether a task is done. */
  bool done = false;
};

/** @brief Whole lines that a picture can stand for. */
struct Inset {
  /** @brief What the picture shows. */
  enum class Kind : std::uint8_t {
    /** @brief A code block marked `mermaid`. */
    kDiagram,
    /** @brief An image with nothing else on its line. */
    kImage,
    /** @brief A table. */
    kTable,
  };
  /** @brief What the picture shows. */
  Kind kind;
  /** @brief Start of the first line. */
  std::size_t begin;
  /** @brief End of the last line, before its line break. */
  std::size_t end;
  /** @brief Mermaid source, address of the image as written, or the lines of
   * the table. */
  std::string source;
  /** @brief The table, whose cells have the places of their text from the
   * beginning of `source`; null for the others. */
  std::shared_ptr<const Block> table = nullptr;
};

/** @brief The words of the date of a task, which a label can stand for. */
struct DateWords {
  /** @brief Where `due:` begins. */
  std::size_t begin;
  /** @brief Just past them. */
  std::size_t end;
  /** @brief The date. */
  Due due;
  /** @brief Whether the task is done. */
  bool done;
  /** @brief How it repeats, if it does. */
  std::optional<Repeat> repeat = std::nullopt;
};

/** @brief Appearance of a note while it is edited. */
struct LiveView {
  /** @brief One entry for every byte of the source. */
  std::vector<ByteStyle> bytes;
  /** @brief Symbols to draw, in order. */
  std::vector<Glyph> glyphs;
  /** @brief Diagrams, images and tables outside of quotes, in order. */
  std::vector<Inset> insets;
  /** @brief Dates of tasks, in order. */
  std::vector<DateWords> dates;
};

/** @brief Works out how to show Markdown that stays editable.
 * @param source Note contents.
 * @return Its appearance.
 */
[[nodiscard]] LiveView ViewLive(std::string_view source);

/** @brief Marks the wiki links that lead to no note, and unmarks the others.
 * @param view How the note looks.
 * @param source Its contents.
 * @param targets Their targets, as Workspace::MissingLinks gives them.
 */
void MarkMissing(LiveView& view, std::string_view source,
                 const std::set<std::string>& targets);

}  // namespace mandua::markdown
