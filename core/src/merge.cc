#include "mandua/merge.h"

#include <algorithm>
#include <vector>

#include <dtl/dtl.hpp>

namespace mandua {
namespace {

using Lines = std::vector<std::string>;

// Base lines [begin, end) are replaced by `lines`.
struct Hunk {
  std::size_t begin;
  std::size_t end;
  Lines lines;

  bool operator==(const Hunk&) const = default;
};

Lines Split(std::string_view text) {
  Lines lines;
  while (!text.empty()) {
    const auto end = text.find('\n');
    const auto length = end == std::string_view::npos ? text.size() : end + 1;
    lines.emplace_back(text.substr(0, length));
    text.remove_prefix(length);
  }
  return lines;
}

std::vector<Hunk> Changes(const Lines& base, const Lines& side) {
  dtl::Diff<std::string, Lines> diff(base, side);
  diff.compose();
  std::vector<Hunk> hunks;
  std::size_t at = 0;
  bool open = false;
  for (const auto& [line, info] : diff.getSes().getSequence()) {
    if (info.type == dtl::SES_COMMON) {
      ++at;
      open = false;
      continue;
    }
    if (!open) hunks.push_back({at, at, {}});
    open = true;
    if (info.type == dtl::SES_DELETE) {
      hunks.back().end = ++at;
    } else {
      hunks.back().lines.push_back(line);
    }
  }
  return hunks;
}

bool Overlap(const Hunk& left, const Hunk& right) {
  return left.begin == right.begin ||
         (left.begin < right.end && right.begin < left.end);
}

}  // namespace

std::optional<std::string> MergeLines(std::string_view base,
                                      std::string_view ours,
                                      std::string_view theirs) {
  const Lines original = Split(base);
  auto hunks = Changes(original, Split(ours));
  const auto other = Changes(original, Split(theirs));
  const auto own = hunks.size();
  for (const auto& hunk : other) {
    bool duplicate = false;
    for (std::size_t i = 0; i < own; ++i) {
      if (hunks[i] == hunk) {
        duplicate = true;
      } else if (Overlap(hunks[i], hunk)) {
        return std::nullopt;
      }
    }
    if (!duplicate) hunks.push_back(hunk);
  }
  std::sort(hunks.begin(), hunks.end(),
            [](const Hunk& left, const Hunk& right) {
              return left.begin < right.begin;
            });

  std::string merged;
  std::size_t at = 0;
  for (const auto& hunk : hunks) {
    for (; at < hunk.begin; ++at) merged += original[at];
    for (const auto& line : hunk.lines) merged += line;
    at = hunk.end;
  }
  for (; at < original.size(); ++at) merged += original[at];
  return merged;
}

}  // namespace mandua
