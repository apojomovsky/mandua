#pragma once

#include "mandua/pdf.h"

namespace mandua::gui {

/** @brief Gets what makes PDF files for the whole app.
 * @return It, which remembers what it learned about the fonts.
 */
[[nodiscard]] pdf::Exporter& SharedExporter();

}  // namespace mandua::gui
