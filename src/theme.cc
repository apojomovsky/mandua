#include "mandua/theme.h"

#include <algorithm>
#include <iterator>

namespace mandua {
namespace {

struct Accent {
  std::uint32_t dark;
  std::uint32_t light;
  std::uint32_t dark_selection;
  std::uint32_t light_selection;
};

// In the order of kAccentNames.
constexpr Accent kAccents[] = {
    {0xa78bfa, 0x7048d8, 0x3a3357, 0xe4dcfb},
    {0x6cb2ff, 0x1d6fd1, 0x26405c, 0xd6e8fc},
    {0x6fd39a, 0x1f8a55, 0x254736, 0xd5f0e0},
    {0xf0a36b, 0xb95a14, 0x52382a, 0xfae2d0},
};
static_assert(std::size(kAccents) == std::size(kAccentNames));

}  // namespace

ThemeColours ColoursOf(const Settings& settings) {
  const auto* const name = std::find(std::begin(kAccentNames),
                                     std::end(kAccentNames), settings.accent);
  const Accent& accent =
      kAccents[name == std::end(kAccentNames) ? 0 : name - kAccentNames];
  if (settings.light_theme) {
    return {0xf3f3f5, 0xffffff,     0xe9e9ee,
            0xdcdce3, 0x2e2e36,     0x111116,
            0x71717f, accent.light, accent.light_selection,
            0xa45a00, 0x1f8a55,     0x1d7a4f};
  }
  return {0x17171c, 0x1e1e24,    0x25252e,
          0x2c2c36, 0xd6d6de,    0xf2f2f7,
          0x808090, accent.dark, accent.dark_selection,
          0xf5b869, 0x6fd39a,    0x94d3a2};
}

}  // namespace mandua
