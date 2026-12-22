#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

class MarkdownStore;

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

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua
