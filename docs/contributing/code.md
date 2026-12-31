# Code and texts

Read this before writing C++ or Kotlin, or any text that people see.

- C++20 in the style of [Drake](https://drake.mit.edu/styleguide/cppguide.html), based on Google's.
  `make format` and clang-tidy settle the rest. Kotlin goes through ktfmt.
- Doxygen comments with `@`, never `\`, for everything in a header: `make docs` refuses gaps.
- Comments say why, not what, in full and short sentences. None that tells the story of the change.
- Files that change notes hold `FilesMutex()`; the comment of each function says who takes it.
- No emojis anywhere: code, documents, commits or replies.

## Texts

- Every text that people see goes through `Tr()`, `Trn()` for numbers or `Mark()` for constants,
  and `tr()` or `trn()` in Kotlin, with whole sentences: never join pieces of one.
- Each has its Latin American Spanish in `core/translations/es.po`, as somebody would say it and not
  word for word. It is the format of gettext: any text editor will do, or one for translators such as
  Poedit. The words to use are at the beginning of the file.
- After changing texts in the code, `make texts` puts the new ones in that file, takes out those that
  nothing shows, and leaves it in order. Then translate those with an empty `msgstr`: `make lint` fails
  while there is one.

## Adding a language

1. Copy `core/translations/es.po` to one with the code of the language, such as `pt.po`. Change its
   `Language` and the words to use, empty each `msgstr`, and translate them.
2. In `core/CMakeLists.txt`, make its table as that of Spanish is made.
3. In `core/include/mandua/language.h` and `core/src/language.cc`, add it to `Language`, `LanguageOf`,
   `Speak`, `LanguageName` and `Translations`. The compiler and the tests find the rest.
4. Dates that are typed and shown have their words in `core/src/dates.cc`.
5. The settings offer what `kLanguages` in `language.h` and `Languages.kt` of the phone list. The texts of
   the installer for Windows are in `apps/desktop/installer.nsi`.
