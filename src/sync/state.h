#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sqlite.h"

namespace mandua::sync {

/** @brief What was last synchronized for one path. */
struct Entry {
  /** @brief Server revision it corresponds to. */
  std::int64_t revision = 0;
  /** @brief Whether that version was a deletion. */
  bool deleted = false;
  /** @brief Hash of its content. */
  std::string hash;
  /** @brief Its content, kept for Markdown only, as the base of a merge. */
  std::string content;
};

/** @brief What tells that a file needs no work, without reading it. */
struct Mark {
  /** @brief Server revision it corresponds to. */
  std::int64_t revision = 0;
  /** @brief Its size and times when it was that version; may be empty. */
  std::string stamp;
};

/** @brief The device's database, `.mandua/sync.sqlite`. */
class State {
 public:
  /** @brief Opens or creates the database of @p root. */
  explicit State(const std::filesystem::path& root);

  /** @brief Returns every path ever synchronized. */
  std::vector<std::string> Paths() const;
  /** @brief Returns the marks of every path ever synchronized. */
  std::map<std::string, Mark> Marks() const;
  /** @brief Remembers that @p path had @p stamp as last synchronized. */
  void SetStamp(std::string_view path, std::string_view stamp);
  /** @brief Returns what was last synchronized for @p path, if anything. */
  std::optional<Entry> Find(std::string_view path) const;
  /**
   * @brief Remembers a synchronized version.
   * @param path Relative file name.
   * @param revision Server revision.
   * @param content File content, or empty for a deletion.
   */
  void Record(std::string_view path, std::int64_t revision,
              const std::optional<std::string>& content);

  /** @brief Returns the stored setting @p name, if any. */
  std::optional<std::string> Setting(std::string_view name) const;
  /** @brief Stores @p value as the setting @p name. */
  void Set(std::string_view name, std::string_view value);
  /** @brief Drops all file records, as when the vault changes. */
  void ForgetFiles();

 private:
  /** @brief The open database. */
  sql::Database database_;
};

}  // namespace mandua::sync
