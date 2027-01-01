#include "mandua/qr.h"

#include <string>

#include <qrcodegen.hpp>

namespace mandua {

QrCode::QrCode(std::string_view text) {
  // More correction would make smaller squares, which are harder to read from a
  // screen, where nothing covers a part of it.
  const auto code = qrcodegen::QrCode::encodeText(std::string(text).c_str(),
                                                  qrcodegen::QrCode::Ecc::LOW);
  size_ = code.getSize();
  squares_.reserve(static_cast<std::size_t>(size_ * size_));
  for (int y = 0; y < size_; ++y) {
    for (int x = 0; x < size_; ++x) squares_.push_back(code.getModule(x, y));
  }
}

bool QrCode::IsDark(int x, int y) const {
  return x >= 0 && y >= 0 && x < size_ && y < size_ &&
         squares_[static_cast<std::size_t>(y * size_ + x)];
}

}  // namespace mandua
