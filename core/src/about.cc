#include "mandua/about.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>

#include "mandua/language.h"

#include "mandua_build_info.h"

namespace mandua {
namespace {

// Major, minor and patch, and the time of the commit.
using Stamp = std::array<std::int64_t, 4>;

std::optional<Stamp> ReadStamp(std::string_view text) {
  constexpr std::string_view ends = ".. ";
  Stamp stamp = {};
  const char* at = text.data();
  const char* const end = at + text.size();
  for (std::size_t i = 0; i < stamp.size(); ++i) {
    const auto read = std::from_chars(at, end, stamp[i]);
    if (read.ec != std::errc() || stamp[i] < 0) return std::nullopt;
    at = read.ptr;
    if (i == ends.size()) break;
    if (at == end || *at != ends[i]) return std::nullopt;
    ++at;
  }
  return at == end ? std::optional(stamp) : std::nullopt;
}

}  // namespace

std::string BuildStamp() {
  return MANDUA_VERSION " " MANDUA_COMMIT_TIME;
}

bool IsOlderBuild(std::string_view there, std::string_view here) {
  const auto one = ReadStamp(there);
  const auto other = ReadStamp(here);
  return one && other && *one < *other;
}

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
