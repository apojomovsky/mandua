#pragma once

#include <string>

namespace mandua::android {

/** @brief Gets every drawing of connecting devices.
 * @return JSON object with one for each name: its `description` in English, and
 * its `shapes`, as in SketchShape.
 */
[[nodiscard]] std::string Sketches();

}  // namespace mandua::android
