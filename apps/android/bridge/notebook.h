#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace mandua::android {

/** @brief How a note looks while it is edited, as plain numbers.
 *
 * Asked at every key, so it does not go through JSON. Places are UTF-16 units.
 */
struct Appearance {
  /** @brief Groups of three: begin, end and what it is.
   *
   * That is a markdown::Look, plus 16 if bold, 32 if italic, 64 if struck and
   * 128 if part of a link. Running text without any of those is left out.
   */
  std::vector<std::int32_t> runs;
  /** @brief Groups of five: markdown::Glyph::Kind, begin, end, lead and whether
   * it is done. */
  std::vector<std::int32_t> glyphs;
  /** @brief Groups of three: markdown::Inset::Kind, begin and end. */
  std::vector<std::int32_t> insets;
  /** @brief Source of each inset. */
  std::vector<std::string> sources;
  /** @brief Groups of three, for the dates of tasks: begin, end, and 0 if it is
   * later, 1 if today, 2 if overdue and 3 if done. */
  std::vector<std::int32_t> dates;
  /** @brief What to show in place of each date, seen from today. */
  std::vector<std::string> labels;
};

/** @brief Works out how a note looks while it is edited.
 * @param text UTF-8 contents.
 * @param missing Targets of its wiki links that lead to no note.
 * @return Its appearance.
 */
[[nodiscard]] Appearance LookOf(std::string_view text,
                                const std::set<std::string>& missing = {});

/** @brief Synchronizes a folder for when no screen shows it.
 * @param root Folder of notes.
 * @return False if it was never connected to a server.
 * @throws std::runtime_error if it fails.
 */
bool SynchronizeOnce(const std::filesystem::path& root);

/** @brief One folder of notes, behind a few functions that are easy to call
 * from another language.
 *
 * Safe to call from several threads, which take turns.
 */
class Notebook {
 public:
  /** @brief Receives `sync` when the state of the synchronization changed and
   * `setup` when setting it up went on; called on other threads. */
  using Listener = std::function<void(std::string_view event)>;

  /** @brief Opens a folder.
   * @param root Folder of notes, created if absent.
   * @param listener Told about what happens on its own.
   * @throws std::runtime_error if it cannot be opened.
   */
  Notebook(const std::filesystem::path& root, Listener listener);

  /** @brief Sends what is left, for a short while. */
  ~Notebook();

  Notebook(const Notebook&) = delete;
  Notebook& operator=(const Notebook&) = delete;

  /** @brief Does something.
   * @param action Name of the action; see kActions in the source.
   * @param details JSON object with what it needs.
   * @return JSON value.
   * @throws std::exception if it fails, with a message for the user, or if
   * there is no such action.
   */
  std::string Call(std::string_view action, std::string_view details);

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua::android
