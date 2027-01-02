#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/markdown_store.h"
#include "mandua/tasks.h"

namespace mandua {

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

/** @brief A note found by its text. */
struct TextMatch {
  /** @brief Note identifier. */
  std::string id;
  /** @brief Its contents when it was indexed. */
  std::string body;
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
   * @return All indexed notes and when they changed, sorted by identifier.
   * @throws std::runtime_error if indexing fails.
   */
  std::vector<NoteStamp> Refresh(const MarkdownStore& store);

  /** @brief Finds notes containing a literal, tokenized phrase.
   * @param phrase Search text; an empty phrase has no matches.
   * @return Matching note identifiers in sorted order.
   * @throws std::runtime_error if the query fails.
   */
  [[nodiscard]] std::vector<std::string> Search(std::string_view phrase) const;

  /** @brief Finds the notes containing every word of a query, best first.
   * @param query Words separated by spaces; each may be only started.
   * @param limit Most notes to return.
   * @param skip Tells which notes to leave out; may be empty.
   * @return Notes and their text.
   * @throws std::runtime_error if the query fails.
   */
  [[nodiscard]] std::vector<TextMatch> Find(
      std::string_view query, std::size_t limit,
      const std::function<bool(const std::string&)>& skip) const;

  /** @brief Reads notes as they were when they were indexed.
   * @param ids Notes to read; those that are not indexed are left out.
   * @param use Receives the place of each in `ids` and its text.
   * @throws std::runtime_error if the query fails.
   */
  void Read(
      const std::vector<std::string>& ids,
      const std::function<void(std::size_t, const std::string&)>& use) const;

  /** @brief Gets the wiki links of all indexed notes.
   * @return Links ordered by source, then position.
   * @throws std::runtime_error if the query fails.
   */
  [[nodiscard]] std::vector<IndexedLink> Links() const;

  /** @brief Gets the tasks of all indexed notes that are not done: those of
   * lists, and those with a date elsewhere.
   * @param last Only those with a date, until this one; if absent, all.
   * @return Tasks in no order; their `begin` is 0.
   * @throws std::runtime_error if the index cannot be read.
   */
  [[nodiscard]] std::vector<DueTask> Tasks(
      std::optional<Day> last = std::nullopt) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua
