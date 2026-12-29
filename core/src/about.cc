#include "mandua/about.h"

#include <algorithm>
#include <format>
#include <string_view>

#include "mandua/language.h"

#include "mandua_build_info.h"

namespace mandua {

BuildInfo AboutBuild() {
#if defined(__clang__)
  const std::string compiler = std::format(
      "Clang {}.{}.{}", __clang_major__, __clang_minor__, __clang_patchlevel__);
#elif defined(__GNUC__)
  const std::string compiler = "GCC " __VERSION__;
#elif defined(_MSC_VER)
  const std::string compiler = "MSVC " + std::to_string(_MSC_VER);
#else
  const std::string compiler = "unknown";
#endif
  return {MANDUA_VERSION, MANDUA_COMMIT, MANDUA_BUILD_TYPE,
          compiler.substr(0, compiler.find_last_not_of(' ') + 1)};
}

std::string MadeInParaguay() {
  return Tr("Made with {0} in Paraguay", kHeart);
}

std::vector<Library> BundledLibraries() {
  std::vector<Library> libraries;
  std::string_view rest = MANDUA_LIBRARIES;
  while (!rest.empty()) {
    const auto entry = rest.substr(0, rest.find(','));
    rest.remove_prefix(std::min(entry.size() + 1, rest.size()));
    const auto equals = entry.find('=');
    libraries.push_back({std::string(entry.substr(0, equals)),
                         std::string(entry.substr(equals + 1))});
  }
  return libraries;
}

}  // namespace mandua
