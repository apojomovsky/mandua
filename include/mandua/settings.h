#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace mandua {

/** @brief User preferences shared by the interfaces.
 *
 * Only `vim_mode` applies to the terminal interface; the rest shape the
 * desktop.
 */
struct Settings {
  /** @brief Whether editors use modal Vim keys. */
  bool vim_mode = false;
  /** @brief Whether the light theme is used instead of the dark one. */
  bool light_theme = false;
  /** @brief Accent colour name: `violet`, `blue`, `green` or `orange`. */
  std::string accent = "violet";
  /** @brief Interface zoom steps; zero is the normal size. */
  int zoom = 0;
  /** @brief Editor font family. */
  std::string editor_font = "Inter";
  /** @brief Editor font size in points, before zoom. */
  int font_size = 12;
  /** @brief Widest writing column in pixels, before zoom. */
  int line_width = 760;
  /** @brief Whether the editor numbers lines. */
  bool line_numbers = false;
  /** @brief Whether long lines wrap. */
  bool word_wrap = true;
  /** @brief Spaces per indentation step. */
  int tab_width = 4;
  /** @brief Pause in typing after which a note is saved, in milliseconds. */
  int autosave_ms = 800;
  /** @brief Width of the sidebar in pixels. */
  int sidebar_width = 270;
  /** @brief Whether the sidebar is shown. */
  bool sidebar_visible = true;
  /** @brief Whether the panel of notes linking to this one is shown. */
  bool backlinks = false;
  /** @brief Whether a set up folder is synchronized without asking. */
  bool auto_sync = true;
};

/** @brief Smallest zoom step. */
inline constexpr int kMinZoom = -4;
/** @brief Largest zoom step. */
inline constexpr int kMaxZoom = 8;

/** @brief Reads the preferences kept in a notes directory.
 * @param root Notes directory.
 * @return Stored preferences; absent or unusable values keep their defaults,
 * and numbers are limited to sensible ranges.
 */
[[nodiscard]] Settings LoadSettings(const std::filesystem::path& root);

/** @brief Stores the preferences in a notes directory.
 * @param root Notes directory.
 * @param settings Preferences to store.
 * @throws std::runtime_error if they cannot be written.
 */
void SaveSettings(const std::filesystem::path& root, const Settings& settings);

/** @brief Reads the notes that were open last time.
 * @param root Notes directory.
 * @return Note identifiers in tab order.
 */
[[nodiscard]] std::vector<std::string> LoadSession(
    const std::filesystem::path& root);

/** @brief Remembers the open notes.
 * @param root Notes directory.
 * @param ids Note identifiers in tab order.
 * @throws std::runtime_error if they cannot be written.
 */
void SaveSession(const std::filesystem::path& root,
                 const std::vector<std::string>& ids);

}  // namespace mandua
