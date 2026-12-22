#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

class MarkdownStore;

/** @brief A wiki link recorded by the index. */
struct IndexedLink {
  /** @brief Note holding the link. */
  std::string source;
  /** @brief Target as written. */
  std::string target;
  /** @brief Line number, from 1. */
  std::size_t line;
  /** @brief That line, possibly shortened. */
  std::string text;
};

/** @brief Disposable SQLite full-text index of a Markdown store.
 *
 * This index stores plaintext. It is not kept up to date automatically:
 * callers must refresh it when files may have changed.
 */
class SearchIndex {
 public:
  /** @brief Opens or creates an index at the given path.
   * @param database Path to the SQLite cache file.
   * @throws std::runtime_error if the database cannot be opened or initialized.
   */
  explicit SearchIndex(const std::filesystem::path& database);

  /** @brief Closes the database.
   */
  ~SearchIndex();

  /** @brief Brings the index up to date, transactionally.
   *
   * Only notes whose size or modification time changed, or which were written
   * moments ago, are read again.
   * @param store Authoritative Markdown store to scan.
   * @return Identifiers of all indexed notes, sorted.
   * @throws std::runtime_error if indexing fails.
   */
  std::vector<std::string> Refresh(const MarkdownStore& store);

  /** @brief Finds notes containing a literal, tokenized phrase.
   * @param phrase Search text; an empty phrase has no matches.
   * @return Matching note identifiers in sorted order.
   * @throws std::runtime_error if the query fails.
   */
  [[nodiscard]] std::vector<std::string> Search(std::string_view phrase) const;

  /** @brief Gets the wiki links of all indexed notes.
   * @return Links ordered by source, then position.
   * @throws std::runtime_error if the query fails.
   */
  [[nodiscard]] std::vector<IndexedLink> Links() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua
