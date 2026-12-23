#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/workspace.h"

namespace mandua {

/** @brief The note currently being edited, shared by interfaces.
 *
 * Remembers the bytes the edit started from so that saving never overwrites
 * changes made elsewhere.
 */
class EditSession {
 public:
  /** @brief Creates a session with no note open.
   * @param workspace Notes to edit; must outlive the session.
   */
  explicit EditSession(Workspace& workspace) : workspace_(workspace) {}

  /** @brief Opens a note, forgetting the previous one without saving it.
   * @param id Note identifier.
   * @return False if the note is absent, leaving no note open.
   * @throws std::runtime_error if the note cannot be read.
   */
  bool Open(std::string_view id);

  /** @brief Forgets the open note without saving. */
  void Close();

  /** @brief Renames the open note, keeping the session on it.
   * @param name New name, as accepted by Workspace::Rename.
   * @param relinked As for Workspace::Rename.
   * @return New identifier.
   * @throws std::invalid_argument if no note is open or the name cannot be
   * used.
   * @throws std::runtime_error if the note cannot be moved.
   */
  const std::string& Rename(std::string_view name,
                            std::vector<std::string>* relinked = nullptr);

  /** @brief Keeps the session on a note that was moved with its folder.
   * @param id New identifier of the open note.
   * @return True if the contents changed too, as when links were rewritten.
   * @throws std::runtime_error if the note cannot be read.
   */
  bool Follow(std::string_view id);

  /** @brief Gets the open note's identifier.
   * @return Identifier, empty when no note is open.
   */
  [[nodiscard]] const std::string& Id() const { return id_; }

  /** @brief Gets the contents last loaded or saved.
   * @return Exact note bytes.
   */
  [[nodiscard]] const std::string& Contents() const { return contents_; }

  /** @brief Tells whether the note cannot be edited as text.
   * @return True for contents that are not UTF-8 or contain NUL.
   */
  [[nodiscard]] bool ReadOnly() const { return read_only_; }

  /** @brief Saves edited contents if they differ from the last saved ones.
   * @param edited New contents.
   * @return Where they were stored, or an empty optional if nothing was saved.
   * On a conflict the session moves to the conflict copy.
   * @throws std::runtime_error if the note cannot be written.
   */
  std::optional<SaveResult> Save(std::string_view edited);

  /** @brief Reloads a note with no unsaved edits after external changes.
   * @return True if the contents changed or the note disappeared.
   * @throws std::runtime_error if the note cannot be read.
   */
  bool Refresh();

 private:
  void Load(std::string contents);

  Workspace& workspace_;
  std::string id_;
  std::string contents_;
  bool read_only_ = false;
};

}  // namespace mandua
