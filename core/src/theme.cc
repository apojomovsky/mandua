#include "mandua/theme.h"

#include <algorithm>
#include <iterator>

namespace mandua {
namespace {

struct Accent {
  std::uint32_t dark;
  std::uint32_t light;
  std::uint32_t dark_link;
  std::uint32_t light_link;
  std::uint32_t dark_selection;
  std::uint32_t light_selection;
};

// In the order of kAccentNames.
constexpr Accent kAccents[] = {
    {0xfb7a5e, 0xa83720, 0xa3c0f2, 0x2d5fae, 0x553028, 0xf8d9cf},
    {0xa78bfa, 0x6a42d2, 0xa78bfa, 0x6a42d2, 0x3a3357, 0xe4dcfb},
    {0x6cb2ff, 0x185aab, 0x6cb2ff, 0x185aab, 0x26405c, 0xd6e8fc},
    {0x6fd39a, 0x1f673f, 0x6fd39a, 0x1f673f, 0x254736, 0xd5f0e0},
    {0xf0a36b, 0x8f430c, 0xf0a36b, 0x8f430c, 0x52382a, 0xfae2d0},
};
static_assert(std::size(kAccents) == std::size(kAccentNames));

}  // namespace

ThemeColours ColoursOf(const Settings& settings) {
  const auto* const name = std::find(std::begin(kAccentNames),
                                     std::end(kAccentNames), settings.accent);
  const Accent& accent =
      kAccents[name == std::end(kAccentNames) ? 0 : name - kAccentNames];
  if (settings.light_theme) {
    return {.sidebar = 0xf2eeea,
            .surface = 0xfffdfb,
            .raised = 0xf3efeb,
            .row = 0xe6dfd9,
            .popup = 0xfffdfb,
            .border = 0xe6e0da,
            .outline = 0xd8d0c9,
            .thumb = 0xb5aca6,
            .text = 0x2f2a28,
            .bright = 0x171312,
            .muted = 0x6a615d,
            .accent = accent.light,
            .link = accent.light_link,
            .selection = accent.light_selection,
            .date = 0x7d4a0d,
            .overdue = 0xa83720,
            .warning = 0x7d4a0d,
            .good = 0x1f673f,
            .code = 0x2f2a28,
            .code_keyword = 0x2d5fae,
            .code_string = 0x1f673f,
            .code_number = 0x7d4a0d};
  }
  return {.sidebar = 0x171516,
          .surface = 0x1f1c1d,
          .raised = 0x2a2627,
          .row = 0x322d2e,
          .popup = 0x252122,
          .border = 0x2c2829,
          .outline = 0x383334,
          .thumb = 0x4a4445,
          .text = 0xcdc7c4,
          .bright = 0xf4f0ed,
          .muted = 0x9c9491,
          .accent = accent.dark,
          .link = accent.dark_link,
          .selection = accent.dark_selection,
          .date = 0xdeb47f,
          .overdue = 0xfb7a5e,
          .warning = 0xe8bd76,
          .good = 0x8fce9b,
          .code = 0xcdc7c4,
          .code_keyword = 0xa3c0f2,
          .code_string = 0x8fce9b,
          .code_number = 0xdeb47f};
}

}  // namespace mandua
