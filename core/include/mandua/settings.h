#pragma once

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

namespace mandua {

/** @brief User preferences shared by the interfaces.
 *
 * Those about fonts, pixels and panels apply to the desktop only.
 */
struct Settings {
  /** @brief Whether editors use modal Vim keys. */
  bool vim_mode = false;
  /** @brief Chosen theme: `system`, `light` or `dark`. */
  std::string theme = "system";
  /** @brief Whether the light theme is in use, as ResolveTheme() works out. It
   * is not stored. */
  bool light_theme = false;
  /** @brief Language of the texts: `system`, `en` or `es`. */
  std::string language = "system";
  /** @brief Accent colour name: `coral`, `violet`, `blue`, `green` or `orange`.
   */
  std::string accent = "coral";
  /** @brief Order of the list of notes: a key of kNoteOrders. */
  std::string sort = "name";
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
  /** @brief Whether the editor hides Markdown symbols away from the cursor. */
  bool live_preview = true;
  /** @brief Whether the row of formatting buttons is shown. */
  bool format_bar = true;
  /** @brief Whether the desktop app leaves its title bar to the desktop. */
  bool system_title_bar = false;
  /** @brief Spaces per indentation step. */
  int tab_width = 4;
  /** @brief Pause in typing after which a note is saved, in milliseconds. */
  int autosave_ms = 800;
  /** @brief Width of the sidebar in pixels. */
  int sidebar_width = 270;
  /** @brief Whether the sidebar is shown. */
  bool sidebar_visible = true;
  /** @brief Whether the window of the desktop app fills the screen. */
  bool maximized = false;
  /** @brief Whether the panel of notes linking to this one is shown. */
  bool backlinks = false;
  /** @brief Whether a set up folder is synchronized without asking. */
  bool auto_sync = true;
  /** @brief Whether the desktop app goes on when its window is closed, once a
   * device is connected. */
  bool stay_open = true;
  /** @brief Whether the app said that it does. */
  bool told_stays = false;
  /** @brief Whether tasks remind on this device. */
  bool reminders = true;
  /** @brief Whether the terminal interface takes the mouse. */
  bool mouse = true;
  /** @brief Whether an app starts at the home instead of the last note. */
  bool start_home = true;
  /** @brief Whether the user chose to start without connecting to a server. */
  bool started_fresh = false;
};

/** @brief Themes to choose from, the default first. */
inline constexpr const char* kThemeNames[] = {"system", "light", "dark"};

/** @brief Works out which theme is in use.
 * @param settings Preferences with the chosen theme; `light_theme` is set.
 * @param system_light Whether the system is light, where that is known.
 */
void ResolveTheme(Settings& settings, bool system_light);

/** @brief Changes from the light theme to the dark one, or back, and chooses it
 * whatever the system has.
 * @param settings Preferences to change.
 */
void ToggleTheme(Settings& settings);

/** @brief Size of the interface at every zoom step, in hundredths. */
inline constexpr int kZooms[] = {70,  75,  80,  90,  100, 110, 120,
                                 130, 150, 160, 180, 200, 220};
/** @brief Smallest zoom step. */
inline constexpr int kMinZoom = -4;
/** @brief Largest zoom step. */
inline constexpr int kMaxZoom = 8;

/** @brief Tells how large a zoom makes everything.
 * @param zoom Steps; beyond the limits, they are the nearest one.
 * @return Hundredths of the normal size.
 */
[[nodiscard]] constexpr int ZoomPercent(int zoom) {
  return kZooms[std::clamp(zoom, kMinZoom, kMaxZoom) - kMinZoom];
}
static_assert(std::size(kZooms) == kMaxZoom - kMinZoom + 1);
static_assert(ZoomPercent(0) == 100);

/** @brief Reads the preferences of a notes directory.
 *
 * If it has none, those of the main notes directory, as given by NotesFolder().
 * @param root Notes directory.
 * @return Stored preferences, with the system taken as dark; absent or unusable
 * values keep their defaults, and numbers are limited to sensible ranges.
 */
[[nodiscard]] Settings LoadSettings(const std::filesystem::path& root);

/** @brief Stores the preferences in a notes directory.
 * @param root Notes directory.
 * @param settings Preferences to store.
 * @throws std::runtime_error if they cannot be written.
 */
void SaveSettings(const std::filesystem::path& root, const Settings& settings);

/** @brief Gives a notes directory without preferences a copy of those of the
 * main one. The main one takes back what an earlier version kept outside. For
 * apps only: agents and commands just read.
 * @param root Notes directory.
 */
void AdoptSettings(const std::filesystem::path& root);

}  // namespace mandua
