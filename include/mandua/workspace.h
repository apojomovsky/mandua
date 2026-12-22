#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/attachments.h"
#include "mandua/markdown_store.h"

namespace mandua {

class SearchIndex;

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

  /** @brief Gets the notes directory.
   * @return Directory given at construction.
   */
  [[nodiscard]] const std::filesystem::path& Root() const { return root_; }

  /** @brief Lists notes, optionally filtered.
   * @param query Identifier substring or full-text phrase; empty lists all.
   * @return Matching identifiers, folders before notes at every level.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<std::string> Notes(std::string_view query = {});

  /** @brief Reads a note.
   * @param id Note identifier.
   * @return Contents, or an empty optional if absent.
   * @throws std::runtime_error if the note cannot be read.
   */
  [[nodiscard]] std::optional<std::string> Read(std::string_view id) const;

  /** @brief Creates a note headed by the given name.
   * @param name Filename, optionally preceded by folders separated by `/`;
   * spaces around each part are removed.
   * @return Identifier of the new note.
   * @throws std::invalid_argument if the name is unusable or already taken.
   * @throws std::runtime_error if the note cannot be written.
   */
  std::string Create(std::string_view name);

  /** @brief Saves an edit without overwriting changes made elsewhere.
   * @param id Note identifier.
   * @param original Contents the edit started from.
   * @param edited New contents.
   * @return Where the edited contents were stored.
   * @throws std::runtime_error if the note cannot be written.
   */
  SaveResult Save(std::string_view id, std::string_view original,
                  std::string_view edited);

  /** @brief Moves a note to the trash directory.
   * @param id Note identifier.
   * @return False if the note was absent.
   * @throws std::runtime_error if the note cannot be moved.
   */
  bool Trash(std::string_view id);

  /** @brief Gives a note a new name, possibly in another folder.
   * @param id Existing note identifier.
   * @param name New name, as accepted by Create.
   * @return New identifier.
   * @throws std::invalid_argument if the note is absent, the name is unusable
   * or another note has it.
   * @throws std::runtime_error if the note cannot be moved.
   */
  std::string Rename(std::string_view id, std::string_view name);

  /** @brief Stores a file for a note to link to; see SaveAttachment.
   * @param id Note identifier.
   * @param name Preferred filename.
   * @param bytes Contents.
   * @return Where it was stored and the Markdown for it.
   * @throws std::invalid_argument if the note is unsafe or the file too large.
   * @throws std::runtime_error if the file cannot be written.
   */
  Attachment Attach(std::string_view id, std::string_view name,
                    std::string_view bytes);

  /** @brief Makes the next search observe external changes. */
  void InvalidateIndex() { index_stale_ = true; }

  /** @brief Reports every change made through this object.
   * @param listener Called after notes are written, moved or trashed.
   */
  void OnChange(std::function<void()> listener) {
    changed_ = std::move(listener);
  }

 private:
  void Announce();

  std::function<void()> changed_;
  std::filesystem::path root_;
  MarkdownStore store_;
  std::unique_ptr<SearchIndex> index_;
  std::vector<std::string> ids_;
  bool index_stale_ = true;
};

}  // namespace mandua
