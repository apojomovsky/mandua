#pragma once

#include <wx/colour.h>
#include <wx/font.h>
#include <wx/string.h>
#include <wx/window.h>

#include "mandua/settings.h"

namespace mandua::gui {

/** @brief Colours of the current theme. */
struct Theme {
  /** @brief Sidebar and chrome background. */
  wxColour sidebar;
  /** @brief Writing surface background. */
  wxColour surface;
  /** @brief Raised elements such as hovered rows. */
  wxColour raised;
  /** @brief Hairline separators. */
  wxColour border;
  /** @brief Primary text. */
  wxColour text;
  /** @brief Strong text such as headings. */
  wxColour bright;
  /** @brief Secondary text. */
  wxColour muted;
  /** @brief Accent used for the caret, links and markers. */
  wxColour accent;
  /** @brief Selected row and text selection background. */
  wxColour selection;
  /** @brief Warnings such as conflicts and failed saves. */
  wxColour warning;
  /** @brief Things in order, such as a working connection. */
  wxColour good;
  /** @brief Code text. */
  wxColour code;
};

/** @brief Gets the current colours.
 * @return Theme chosen by the last ApplyTheme.
 */
const Theme& Colours();

/** @brief Switches colours and zoom, and restyles native controls.
 *
 * Windows that cache a colour or a font must be restyled afterwards.
 * @param settings Preferences holding the theme, accent and zoom.
 */
void ApplyTheme(const Settings& settings);

/** @brief How much larger than the text the title of a note is. */
inline constexpr double kTitleScale = 1.4;
/** @brief The same for subtitles. */
inline constexpr double kSubtitleScale = 1.2;
/** @brief The same for all other headings. */
inline constexpr double kSectionScale = 1.1;

/** @brief Gets the interface font at the current zoom.
 * @param points Size in points at normal zoom.
 * @param weight Font weight.
 * @return Inter, or the closest font the system substitutes.
 */
wxFont UiFont(double points, wxFontWeight weight = wxFONTWEIGHT_NORMAL);

/** @brief Scales a length by the display density and the current zoom.
 * @param window Window the length belongs to.
 * @param dip Length in device-independent pixels at normal zoom.
 * @return Length in pixels.
 */
int Px(const wxWindow* window, int dip);

/** @brief Tells how large a zoom makes everything.
 * @param zoom Steps, as in the settings.
 * @return Text such as `110%`.
 */
wxString Percentage(int zoom);

/** @brief Undoes the scaling of Px.
 * @param window Window the length belongs to.
 * @param pixels Length in pixels.
 * @return Length in device-independent pixels at normal zoom.
 */
int Dip(const wxWindow* window, int pixels);

}  // namespace mandua::gui
