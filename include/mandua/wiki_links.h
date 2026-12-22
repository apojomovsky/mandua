#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mandua {

/** @brief One `[[link]]` in a note. Positions are byte offsets. */
struct WikiLink {
  /** @brief Where `[[` starts. */
  std::size_t begin;
  /** @brief Just past `]]`. */
  std::size_t end;
  /** @brief What is linked, as written, without the label. */
  std::string target;
  /** @brief Line number, from 1. */
  std::size_t line;
};

/** @brief Finds the wiki links of a note, ignoring code.
 * @param source Note contents.
 * @return Links in order of appearance.
 */
[[nodiscard]] std::vector<WikiLink> FindWikiLinks(std::string_view source);

/** @brief Decides which note a link target means. */
class LinkResolver {
 public:
  /** @brief Prepares to resolve among some notes.
   * @param ids Identifiers of all notes.
   */
  explicit LinkResolver(const std::vector<std::string>& ids);

  /** @brief Finds the note a target means.
   * @param from Note holding the link.
   * @param target Target, possibly with a `#heading`.
   * @return Note identifier, or an empty optional if there is none.
   */
  [[nodiscard]] std::optional<std::string> Resolve(
      std::string_view from, std::string_view target) const;

  /** @brief Gets the shortest target meaning a note.
   * @param id Existing note.
   * @param from Note that will hold the link.
   * @return Its name if that is enough, otherwise its identifier.
   */
  [[nodiscard]] std::string NameFor(std::string_view id,
                                    std::string_view from) const;

 private:
  [[nodiscard]] std::optional<std::string> Match(std::string_view from,
                                                 std::string_view name) const;

  // Lowercase identifier or final part to the identifiers bearing it.
  std::unordered_map<std::string, std::vector<std::string>> ids_;
  std::unordered_map<std::string, std::vector<std::string>> names_;
};

/** @brief Makes the identifier a missing link would be created as.
 * @param from Note holding the link.
 * @param target Target, possibly with a `#heading`.
 * @return Identifier, in the folder of `from` if the target names none; empty
 * if the target names no note.
 */
[[nodiscard]] std::string NewLinkedNote(std::string_view from,
                                        std::string_view target);

/** @brief Rewrites links so that they survive a rename.
 * @param source Contents of one note.
 * @param from_before Identifier of that note before the rename.
 * @param from_after Identifier of that note after it.
 * @param before Notes before the rename.
 * @param after Notes after it.
 * @param old_id Identifier that was renamed.
 * @param new_id What it was renamed to.
 * @return Contents, changed only in targets that would otherwise break.
 */
[[nodiscard]] std::string Retarget(std::string_view source,
                                   std::string_view from_before,
                                   std::string_view from_after,
                                   const LinkResolver& before,
                                   const LinkResolver& after,
                                   std::string_view old_id,
                                   std::string_view new_id);

}  // namespace mandua
