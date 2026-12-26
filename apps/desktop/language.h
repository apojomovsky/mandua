#pragma once

#include <wx/string.h>

#include <concepts>
#include <cstddef>
#include <string>
#include <string_view>

#include "mandua/language.h"

namespace mandua::gui {

/** @brief Turns text of the core into text of wxWidgets.
 * @param text UTF-8 text.
 * @return The same.
 */
inline wxString Utf(std::string_view text) {
  return wxString::FromUTF8(text.data(), text.size());
}

/** @brief Turns a value into text for Tr().
 * @param value Text.
 * @return The same in UTF-8.
 */
inline std::string Shown(const wxString& value) {
  return value.utf8_string();
}

/** @brief Turns a value into text for Tr().
 * @param value Number.
 * @return Its digits.
 */
inline std::string Shown(std::integral auto value) {
  return std::to_string(value);
}

/** @brief Gives a text in the language in use, as mandua::Tr does.
 * @param english Whole text in English.
 * @param values Texts or numbers to fill in.
 * @return Text to show.
 */
template <typename... Values>
[[nodiscard]] wxString Tr(std::string_view english, const Values&... values) {
  return Utf(mandua::Tr(english, Shown(values)...));
}

/** @brief Gives a text about a number of things, as mandua::Trn does.
 * @param count How many.
 * @param one Text for one.
 * @param many Text for any other number.
 * @param values Texts or numbers for `{1}` and on.
 * @return Text to show.
 */
template <typename... Values>
[[nodiscard]] wxString Trn(std::size_t count, std::string_view one,
                           std::string_view many, const Values&... values) {
  return Tr(count == 1 ? one : many, count, values...);
}

}  // namespace mandua::gui
