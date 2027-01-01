#pragma once

#include <string_view>
#include <vector>

namespace mandua {

/** @brief A QR code, as squares that are dark or not. */
class QrCode {
 public:
  /** @brief Draws a text.
   * @param text Text, such as a link.
   * @throws std::length_error if it is too long for a code.
   */
  explicit QrCode(std::string_view text);

  /** @brief Gets how many squares a side has, without the margin.
   * @return Number of squares.
   */
  [[nodiscard]] int Size() const { return size_; }

  /** @brief Tells how a square is.
   * @param x Column, from 0; any other is in the margin.
   * @param y Row, as `x`.
   * @return Whether it is dark.
   */
  [[nodiscard]] bool IsDark(int x, int y) const;

 private:
  int size_ = 0;
  std::vector<bool> squares_;
};

/** @brief How many light squares a QR code needs around it to be read. */
inline constexpr int kQrMargin = 4;

}  // namespace mandua
