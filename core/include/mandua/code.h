#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mandua::markdown {

/** @brief What a piece of a program is, to tell it apart by its colour. */
enum class Ink : std::uint8_t {
  /** @brief Anything else. */
  kPlain,
  /** @brief Word of the language, name of a key or tag. */
  kKeyword,
  /** @brief Text between quotes. */
  kString,
  /** @brief Number or constant. */
  kNumber,
  /** @brief Comment. */
  kComment,
};

/** @brief A piece of a program that is not plain. */
struct InkRun {
  /** @brief Where it starts. */
  std::size_t begin;
  /** @brief Just past it. */
  std::size_t end;
  /** @brief What it is. */
  Ink ink;
};

/** @brief Tells apart the pieces of a program.
 * @param language Name of the language, as a code block says it.
 * @param code Text of the program, which may be wrong or incomplete.
 * @return What is not plain, in order; nothing for an unknown language.
 */
[[nodiscard]] std::vector<InkRun> ColourCode(std::string_view language,
                                             std::string_view code);

}  // namespace mandua::markdown
