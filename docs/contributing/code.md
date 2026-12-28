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
- Each has its Latin American Spanish in `core/src/spanish.h`, in the order of the keys, as somebody
  would say it and not word for word. `make lint` finds those missing and those left over.
