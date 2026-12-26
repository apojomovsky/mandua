#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mandua::android {

/** @brief Converts places in a text between bytes, as the core has them, and
 * UTF-16 units, as Android does. */
class Units {
 public:
  /** @brief Reads a text once.
   * @param text UTF-8 text.
   */
  explicit Units(std::string_view text);

  /** @brief Gets the unit at a byte.
   * @param byte Place in bytes; past the end counts as the end.
   * @return Place in units, that of the character the byte belongs to.
   */
  [[nodiscard]] std::size_t FromByte(std::size_t byte) const;

  /** @brief Gets the byte at a unit.
   * @param unit Place in units; past the end counts as the end.
   * @return Place in bytes, at the start of a character.
   */
  [[nodiscard]] std::size_t ToByte(std::size_t unit) const;

 private:
  std::size_t size_;
  // The unit of every byte and of the end; empty if they are all the same.
  std::vector<std::uint32_t> units_;
};

}  // namespace mandua::android
