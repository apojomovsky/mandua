#pragma once

#include <wx/bmpbndl.h>
#include <wx/iconbndl.h>

namespace mandua::gui {

/** @brief Gets the logo for the background of the current theme, sharp at any
 * size.
 * @param size Side in device-independent pixels.
 * @return Square picture without a background; ask again after ApplyTheme.
 */
[[nodiscard]] wxBitmapBundle Logo(int size);

/** @brief Gets the logo for title bars, docks and task switchers, on a tile
 * that shows on any background.
 * @return Icons of the usual sizes.
 */
[[nodiscard]] wxIconBundle LogoIcons();

}  // namespace mandua::gui
