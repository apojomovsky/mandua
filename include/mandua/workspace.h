#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/markdown_store.h"

namespace mandua {

class SearchIndex;

/** @brief A note as shown in lists. */
struct NoteSummary {
  /** @brief Note identifier. */
  std::string id;
  /** @brief First non-blank line without heading marks, or the identifier. */
  std::string title;
};

/** @brief Outcome of saving an edited note. */
struct SaveResult {
  /** @brief Identifier that now holds the edited contents. */
  std::string id;
  /** @brief True if the contents were saved as a separate conflict copy. */
  bool conflict;
};

/** @brief Application operations on a notes directory, shared by interfaces. */
class Workspace {
 public:
  /** @brief Opens or creates a notes directory.
   * @param root Directory holding the notes.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  explicit Workspace(const std::filesystem::path& root);

  /** @brief Closes the search index. */
  ~Workspace();

  /** @brief Lists notes, optionally filtered.
   * @param query Identifier substring or full-text phrase; empty lists all.
   * @return Matching notes sorted by identifier.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<NoteSummary> notes(std::string_view query = {});

  /** @brief Reads a note.
   * @param id Note identifier.
   * @return Contents, or an empty optional if absent.
   * @throws std::runtime_error if the note cannot be read.
   */
  [[nodiscard]] std::optional<std::string> read(std::string_view id) const;

  /** @brief Creates a note headed by the given name.
   * @param name Human-readable name, converted to an identifier.
   * @return Identifier of the new note.
   * @throws std::invalid_argument if the name is unusable or already taken.
   * @throws std::runtime_error if the note cannot be written.
   */
  std::string create(std::string_view name);

  /** @brief Saves an edit without overwriting changes made elsewhere.
   * @param id Note identifier.
   * @param original Contents the edit started from.
   * @param edited New contents.
   * @return Where the edited contents were stored.
   * @throws std::runtime_error if the note cannot be written.
   */
  SaveResult save(std::string_view id, std::string_view original,
                  std::string_view edited);

  /** @brief Moves a note to the trash directory.
   * @param id Note identifier.
   * @return False if the note was absent.
   * @throws std::runtime_error if the note cannot be moved.
   */
  bool trash(std::string_view id);

  /** @brief Makes the next search observe external changes. */
  void invalidate_index() { index_stale_ = true; }

 private:
  std::filesystem::path root_;
  MarkdownStore store_;
  std::unique_ptr<SearchIndex> index_;
  bool index_stale_ = true;
};

}  // namespace mandua
