#include "mandua/language.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

#include "spanish.h"

namespace mandua {
namespace {

// Read by every thread that has something to say.
std::atomic<Language> spoken = Language::kEnglish;

std::string_view Find(std::string_view english) {
  const auto texts = Translations();
  const auto found =
      std::lower_bound(texts.begin(), texts.end(), english,
                       [](const Translation& entry, std::string_view wanted) {
                         return entry.english < wanted;
                       });
  // An untranslated text is better than none; the linter finds them.
  return found != texts.end() && found->english == english ? found->other
                                                           : english;
}

}  // namespace

Language LanguageOf(std::string_view locale) {
  const auto end = locale.find_first_of("_-.@");
  return locale.substr(0, end) == "es" ? Language::kSpanish
                                       : Language::kEnglish;
}

std::string LocaleOfUser() {
#ifdef _WIN32
  // Such as "es-PY".
  wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
  GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH);
  std::string locale;
  for (const wchar_t* at = name; *at != 0; ++at) {
    locale += static_cast<char>(*at);
  }
  return locale;
#else
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = std::getenv(name);
    if (value != nullptr && *value != '\0') return value;
  }
  return {};
#endif
}

void Speak(std::string_view setting, std::string_view locale) {
  spoken = setting == "en" || setting == "es" ? LanguageOf(setting)
                                              : LanguageOf(locale);
}

std::string LanguageName(std::string_view setting) {
  if (setting == "en") return "English";
  if (setting == "es") return "Español";
  return Tr("System");
}

Language Spoken() {
  return spoken;
}

std::span<const Translation> Translations() {
  if (Spoken() == Language::kSpanish) return kSpanishTexts;
  return {};
}

std::string language::Fill(std::string_view english,
                           std::initializer_list<std::string> values) {
  const auto text = Find(english);
  std::string filled;
  for (std::size_t at = 0; at < text.size(); ++at) {
    const bool place = at + 2 < text.size() && text[at] == '{' &&
                       text[at + 1] >= '0' && text[at + 1] <= '9' &&
                       text[at + 2] == '}';
    const auto which = place ? static_cast<std::size_t>(text[at + 1] - '0') : 0;
    if (!place || which >= values.size()) {
      filled += text[at];
      continue;
    }
    filled += *(values.begin() + which);
    at += 2;
  }
  return filled;
}

}  // namespace mandua
