#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/text.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief A text with the parts that match a query. */
struct MarkedText {
  /** @brief The text. */
  std::string text;
  /** @brief Bytes of it that match, in order. */
  std::vector<Span> marks;
};

/** @brief A note found. */
struct FoundNote {
  /** @brief Note identifier. */
  std::string id;
  /** @brief Its name, without folders. */
  MarkedText name;
  /** @brief Its folder; empty at the top level. */
  MarkedText folder;
  /** @brief Whether it was found by its text, not by its name. */
  bool by_text = false;
  /** @brief Piece of the line found, if by its text. */
  MarkedText line;
  /** @brief Byte of the note where the match is, if by its text. */
  std::size_t at = 0;
};

/** @brief Finds notes while a query is typed, for a popup. */
class Finder {
 public:
  /** @brief Takes the notes there are now.
   * @param workspace Notes to find; must outlive this.
   * @param shown Note on the screen, which is not worth offering first.
   * @throws std::runtime_error if the notes cannot be listed.
   */
  Finder(Workspace& workspace, std::string_view shown);

  /** @brief Finds notes.
   * @param query What was typed.
   * @return Those found by name, or used lately without a query, and then those
   * found by their text; best first.
   * @throws std::runtime_error if the notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<FoundNote> Find(std::string_view query);

  /** @brief Tells whether the last query is in the text of more notes than
   * those that were given.
   * @return False if they were all. */
  [[nodiscard]] bool MoreTexts() const { return more_texts_; }

  /** @brief Tells whether a note is called exactly so.
   * @param id Identifier typed.
   * @return True if it cannot be created.
   */
  [[nodiscard]] bool Exists(std::string_view id) const;

 private:
  Workspace& workspace_;
  // Those used lately first, then in the order of the sidebar.
  std::vector<std::string> ids_;
  std::size_t recent_ = 0;
  bool more_texts_ = false;
};

/** @brief Cuts the part of a note to show before opening it.
 * @param contents Markdown of the note.
 * @param at Byte that must be in it.
 * @return Markdown from the beginning, or from a little before that byte.
 */
[[nodiscard]] std::string PreviewSource(std::string_view contents,
                                        std::size_t at);

}  // namespace mandua
