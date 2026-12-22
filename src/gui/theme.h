#pragma once

#include <wx/colour.h>
#include <wx/font.h>
#include <wx/string.h>

namespace mandua::gui {

/** @brief Sidebar and chrome background. */
inline const wxColour kSidebar(23, 23, 28);
/** @brief Writing surface background. */
inline const wxColour kSurface(30, 30, 36);
/** @brief Raised elements such as the quick switcher and hovered rows. */
inline const wxColour kRaised(37, 37, 46);
/** @brief Hairline separators. */
inline const wxColour kBorder(44, 44, 54);
/** @brief Primary text. */
inline const wxColour kText(214, 214, 222);
/** @brief Strong text such as headings. */
inline const wxColour kBright(242, 242, 247);
/** @brief Secondary text. */
inline const wxColour kMuted(128, 128, 144);
/** @brief Accent used for the caret, links and markers. */
inline const wxColour kAccent(167, 139, 250);
/** @brief Selected row and text selection background. */
inline const wxColour kSelection(58, 51, 87);
/** @brief Warnings such as conflicts and failed saves. */
inline const wxColour kWarning(245, 184, 105);
/** @brief Code text. */
inline const wxColour kCode(148, 211, 162);

/** @brief Gets the interface font.
 * @param points Size in points.
 * @param weight Font weight.
 * @return Inter, or the closest font the system substitutes.
 */
inline wxFont UiFont(double points, wxFontWeight weight = wxFONTWEIGHT_NORMAL) {
  return wxFont(wxFontInfo(points).FaceName("Inter").Weight(weight));
}

}  // namespace mandua::gui
