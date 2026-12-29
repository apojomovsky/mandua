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
  /** @brief Raised elements such as hovered rows and code. */
  wxColour raised;
  /** @brief Selected row. */
  wxColour row;
  /** @brief Background of menus and dialogs. */
  wxColour popup;
  /** @brief Hairline separators. */
  wxColour border;
  /** @brief Border of fields, buttons and empty checkboxes. */
  wxColour outline;
  /** @brief Scroll bars. */
  wxColour thumb;
  /** @brief Primary text. */
  wxColour text;
  /** @brief Strong text such as headings. */
  wxColour bright;
  /** @brief Secondary text. */
  wxColour muted;
  /** @brief Markers, the caret and what is active or done. */
  wxColour accent;
  /** @brief What can be followed. */
  wxColour link;
  /** @brief Background of selected text. */
  wxColour selection;
  /** @brief Today, in a task. */
  wxColour date;
  /** @brief A task that is late. */
  wxColour overdue;
  /** @brief Warnings such as conflicts and failed saves. */
  wxColour warning;
  /** @brief Things in order, such as a working connection. */
  wxColour good;
  /** @brief Code text. */
  wxColour code;
  /** @brief Words of a language, in code. */
  wxColour code_keyword;
  /** @brief Strings, in code. */
  wxColour code_string;
  /** @brief Numbers and constants, in code. */
  wxColour code_number;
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

#ifndef __WXGTK__
/** @brief Gives native controls our colours, where there is no style sheet.
 *
 * What has chosen a colour itself keeps it.
 * @param window Window to go through, with everything in it.
 */
void Dress(wxWindow* window);
#endif

/** @brief How much larger than the text the title of a note is. */
inline constexpr double kTitleScale = 1.6;
/** @brief The same for subtitles. */
inline constexpr double kSubtitleScale = 1.25;
/** @brief The same for all other headings. */
inline constexpr double kSectionScale = 1.1;

/** @brief The size that rows have room for, all being as high.
 *
 * Titles are larger: what is left over and under their letters goes into the
 * rows around them.
 */
inline constexpr double kRowScale = 1.4;

/** @brief Gets the interface font at the current zoom.
 * @param points Size in points at normal zoom.
 * @param weight Font weight.
 * @return Inter, or the closest font the system substitutes.
 */
wxFont UiFont(double points, wxFontWeight weight = wxFONTWEIGHT_NORMAL);

/** @brief Makes what is drawn first in memory have texts as large as in a
 * window. On Windows they would have the scale that the screen had on logging
 * in.
 * @param dc Where it is drawn, before it is given a font.
 * @param window Window that it is for.
 */
void UseScaleOf(wxDC& dc, const wxWindow* window);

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
