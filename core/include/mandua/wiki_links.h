#pragma once

#include <cstddef>
#include <functional>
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

  /** @brief Gets the heading that a target names.
   * @param from Note holding the link.
   * @param target Target, possibly with a `#heading`.
   * @return What follows the `#`; empty if it is part of the name of a note.
   */
  [[nodiscard]] std::string Heading(std::string_view from,
                                    std::string_view target) const;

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

/** @brief Gives the new identifier of a note, or the same if it stays. */
using Renames = std::function<std::string(const std::string& id)>;

/** @brief Rewrites links so that they survive notes being renamed.
 * @param source Contents of one note.
 * @param from Identifier of that note before.
 * @param before Notes before.
 * @param after Notes after.
 * @param renames What each note is called after.
 * @return Contents, changed only in targets that would otherwise break.
 */
[[nodiscard]] std::string Retarget(std::string_view source,
                                   const std::string& from,
                                   const LinkResolver& before,
                                   const LinkResolver& after,
                                   const Renames& renames);

}  // namespace mandua
