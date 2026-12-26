#pragma once

#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

#include "mandua/language.h"

namespace mandua {

/** @brief A language that the apps speak. */
enum class Language { kEnglish, kSpanish };

/** @brief A text and its translation. */
struct Translation {
  /** @brief The text as it is in the code, in English. */
  std::string_view english;
  /** @brief The same in the other language. */
  std::string_view other;
};

/** @brief Tells the language of a locale.
 * @param locale Such as `es_PY.UTF-8` or `es-419`.
 * @return Spanish for any Spanish, and English for the rest.
 */
[[nodiscard]] Language LanguageOf(std::string_view locale);

/** @brief Gets the locale that the environment asks for messages.
 * @return What `LC_ALL`, `LC_MESSAGES` or `LANG` say, in that order.
 */
[[nodiscard]] std::string LocaleOfUser();

/** @brief Chooses the language of all texts from here on.
 *
 * Without it they are in English, as programs for programs need.
 * @param setting `en`, `es`, or anything else for that of the system.
 * @param locale Locale of the system.
 */
void Speak(std::string_view setting, std::string_view locale = LocaleOfUser());

/** @brief Gets the language in use.
 * @return The last one chosen.
 */
[[nodiscard]] Language Spoken();

/** @brief Values of the setting of the language, as they are offered. */
inline constexpr const char* kLanguages[] = {"system", "en", "es"};

/** @brief Gets what a value of the setting is called.
 * @param setting One of kLanguages; any other counts as that of the system.
 * @return The name of a language in itself, or what stands for the system.
 */
[[nodiscard]] std::string LanguageName(std::string_view setting);

/** @brief Lists the translations of the language in use.
 * @return Texts sorted by their English; none for English.
 */
[[nodiscard]] std::span<const Translation> Translations();

/** @brief Marks a text that is translated later, where it is shown.
 * @param english Text in English.
 * @return The same.
 */
constexpr const char* Mark(const char* english) {
  return english;
}

namespace language {

/** @brief Translates a text and fills it in.
 * @param english Text in English, with places such as `{0}`.
 * @param values What goes in those places.
 * @return Text to show.
 */
[[nodiscard]] std::string Fill(std::string_view english,
                               std::initializer_list<std::string> values);

/** @brief Turns a value into text.
 * @param value Text.
 * @return The same.
 */
inline std::string Shown(std::string_view value) {
  return std::string(value);
}

/** @brief Turns a value into text.
 * @param value Number.
 * @return Its digits.
 */
inline std::string Shown(std::integral auto value) {
  return std::to_string(value);
}

}  // namespace language

/** @brief Gives a text in the language in use.
 * @param english Whole text in English, as it is in the table; `{0}` is the
 * first value and `{1}` the second.
 * @param values Texts or numbers to fill in.
 * @return Text to show.
 */
template <typename... Values>
[[nodiscard]] std::string Tr(std::string_view english,
                             const Values&... values) {
  return language::Fill(english, {language::Shown(values)...});
}

/** @brief Gives a text about a number of things in the language in use.
 * @param count How many, which is `{0}`.
 * @param one Text for one.
 * @param many Text for any other number.
 * @param values Texts or numbers for `{1}` and on.
 * @return Text to show.
 */
template <typename... Values>
[[nodiscard]] std::string Trn(std::size_t count, std::string_view one,
                              std::string_view many, const Values&... values) {
  return Tr(count == 1 ? one : many, count, values...);
}

}  // namespace mandua
