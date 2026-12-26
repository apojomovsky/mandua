#include "android/bridge/units.h"

#include <algorithm>

namespace mandua::android {

Units::Units(std::string_view text) : size_(text.size()) {
  const auto is_ascii = [](char c) {
    return static_cast<unsigned char>(c) < 0x80;
  };
  if (std::all_of(text.begin(), text.end(), is_ascii)) return;
  units_.reserve(text.size() + 1);
  std::uint32_t next = 0;
  std::uint32_t current = 0;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    // The bytes after the first one belong to the same character.
    if ((byte & 0xc0U) != 0x80U) {
      current = next;
      next += byte >= 0xf0 ? 2 : 1;
    }
    units_.push_back(current);
  }
  units_.push_back(next);
}

std::size_t Units::FromByte(std::size_t byte) const {
  byte = std::min(byte, size_);
  return units_.empty() ? byte : units_[byte];
}

std::size_t Units::ToByte(std::size_t unit) const {
  if (units_.empty()) return std::min(unit, size_);
  if (unit >= units_.back()) return size_;
  // The last character that starts there or before.
  const auto after = std::upper_bound(units_.begin(), units_.end(), unit) - 1;
  return static_cast<std::size_t>(
      std::lower_bound(units_.begin(), units_.end(), *after) - units_.begin());
}

}  // namespace mandua::android
