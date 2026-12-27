#include "mandua/language.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/commands.h"

#include "english_in.h"

namespace mandua {
namespace {

TEST_CASE("Any Spanish is Spanish, and the rest English", "[language]") {
  for (const auto* locale :
       {"es", "es_PY.UTF-8", "es-419", "es_ES@euro", "es.UTF-8"}) {
    CHECK(LanguageOf(locale) == Language::kSpanish);
  }
  for (const auto* locale :
       {"", "C", "C.UTF-8", "en_US.UTF-8", "fr_FR", "est", "et_EE", "POSIX"}) {
    CHECK(LanguageOf(locale) == Language::kEnglish);
  }
}

TEST_CASE("The setting wins over the system", "[language]") {
  const Speaking after("en");
  Speak("system", "es_MX.UTF-8");
  CHECK(Spoken() == Language::kSpanish);
  Speak("en", "es_MX.UTF-8");
  CHECK(Spoken() == Language::kEnglish);
  Speak("es", "fr_FR.UTF-8");
  CHECK(Spoken() == Language::kSpanish);
  // As an unknown value of a later version.
  Speak("pt", "de_DE.UTF-8");
  CHECK(Spoken() == Language::kEnglish);
}

// Windows has a setting instead.
#ifndef _WIN32
TEST_CASE("The environment is asked in the usual order", "[language]") {
  unsetenv("LC_ALL");
  unsetenv("LC_MESSAGES");
  setenv("LANG", "es_PY.UTF-8", 1);
  CHECK(LocaleOfUser() == "es_PY.UTF-8");
  setenv("LC_MESSAGES", "en_US.UTF-8", 1);
  CHECK(LocaleOfUser() == "en_US.UTF-8");
  setenv("LC_ALL", "", 1);
  CHECK(LocaleOfUser() == "en_US.UTF-8");
  setenv("LC_ALL", "C", 1);
  CHECK(LocaleOfUser() == "C");
  unsetenv("LC_ALL");
  unsetenv("LC_MESSAGES");
  unsetenv("LANG");
}
#endif

TEST_CASE("Texts are filled in, in any language", "[language]") {
  CHECK(Tr("Settings") == "Settings");
  CHECK(Tr("Created {0}", "a {0} b") == "Created a {0} b");
  CHECK(Tr("Nobody wrote {1} before {0}", 1, "two") ==
        "Nobody wrote two before 1");
  CHECK(Trn(1, "{0} note", "{0} notes") == "1 note");
  CHECK(Trn(0, "{0} note", "{0} notes") == "0 notes");
  // Braces that are not a place, and places without a value, stay.
  CHECK(Tr("{} {x} {3} {") == "{} {x} {3} {");

  const Speaking spanish("es");
  CHECK(Tr("Settings") == "Configuración");
  CHECK(Tr("Created {0}", "a {0} b") == "Se creó a {0} b");
  CHECK(Trn(1, "{0} note", "{0} notes") == "1 nota");
  CHECK(Trn(2, "{0} note", "{0} notes") == "2 notas");
  CHECK(Tr("Nobody translated this") == "Nobody translated this");
}

TEST_CASE("Languages are named in themselves", "[language]") {
  const Speaking spanish("es");
  std::string names;
  for (const auto* setting : kLanguages) names += LanguageName(setting) + " ";
  CHECK(names == "Sistema English Español ");
}

TEST_CASE("Commands are still told apart by their names", "[language]") {
  const Speaking spanish("es");
  std::set<std::string> titles;
  for (const auto& command : kCommands) titles.insert(Tr(command.title));
  CHECK(titles.size() == std::size(kCommands));
}

TEST_CASE("The table can be searched", "[language]") {
  const Speaking spanish("es");
  const auto texts = Translations();
  REQUIRE(texts.size() > 300);
  CHECK(std::is_sorted(texts.begin(), texts.end(),
                       [](const Translation& a, const Translation& b) {
                         return a.english < b.english;
                       }));
  CHECK(std::adjacent_find(texts.begin(), texts.end(),
                           [](const Translation& a, const Translation& b) {
                             return a.english == b.english;
                           }) == texts.end());
}

}  // namespace
}  // namespace mandua
