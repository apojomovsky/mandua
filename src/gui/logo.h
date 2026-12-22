#pragma once

#include <wx/bmpbndl.h>
#include <wx/iconbndl.h>

namespace mandua::gui {

/** @brief Gets the logo, sharp at any size.
 * @param size Side in device-independent pixels.
 * @return Picture drawn from `assets/icon.svg`.
 */
[[nodiscard]] wxBitmapBundle Logo(int size);

/** @brief Gets the logo for title bars, docks and task switchers.
 * @return Icons of the usual sizes.
 */
[[nodiscard]] wxIconBundle LogoIcons();

}  // namespace mandua::gui
