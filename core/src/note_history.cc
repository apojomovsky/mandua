#include "mandua/note_history.h"

#include <algorithm>
#include <system_error>

#include "mandua/files.h"

namespace mandua {
namespace {

// Shown for less, a note was only passed by.
constexpr auto kLongEnough = std::chrono::seconds(1);

bool SameLine(const NotePlace& one, const NotePlace& other) {
  return one.id == other.id && one.line == other.line;
}

bool IsThere(const std::filesystem::path& root, const std::string& id) {
  std::error_code ignored;
  return std::filesystem::is_regular_file(root / PathFromUtf8(id + ".md"),
                                          ignored);
}

}  // namespace

NotePlace PlaceIn(std::string id, std::string_view text, std::size_t at) {
  at = std::min(at, text.size());
  const auto before = text.substr(0, at);
  // The start of the text if there is no line before.
  const std::size_t begin = before.rfind('\n') + 1;
  NotePlace place;
  place.id = std::move(id);
  place.line =
      static_cast<std::size_t>(std::count(before.begin(), before.end(), '\n'));
  place.column = at - begin;
  place.text = text.substr(begin, text.find('\n', at) - begin);
  return place;
}

std::size_t FindPlace(std::string_view text, const NotePlace& place) {
  std::size_t numbered = 0;
  std::optional<std::size_t> same;
  std::size_t nearest = 0;
  std::size_t begin = 0;
  for (std::size_t line = 0;; ++line) {
    const auto end = text.find('\n', begin);
    if (line <= place.line) numbered = begin;
    if (text.substr(begin, end - begin) == place.text) {
      const auto away =
          line < place.line ? place.line - line : line - place.line;
      if (!same || away < nearest) {
        same = begin;
        nearest = away;
      }
    }
    if (end == std::string_view::npos) break;
    begin = end + 1;
  }
  return same ? *same + place.column : numbered;
}

void NoteHistory::Leave(NotePlace from, bool glance, Clock::time_point now) {
  forward_.clear();
  const bool passed = glance && glanced_ && now - *glanced_ < kLongEnough;
  glanced_ = glance ? std::optional(now) : std::nullopt;
  if (passed) return;
  // The same line is there once, with the last place in it.
  if (!back_.empty() && SameLine(back_.back(), from)) back_.pop_back();
  back_.push_back(std::move(from));
  if (back_.size() > kMost) back_.erase(back_.begin());
}

void NoteHistory::LeaveFor(NotePlace from, const NotePlace& to, bool glance,
                           Clock::time_point now) {
  if (!SameLine(from, to)) Leave(std::move(from), glance, now);
}

std::optional<NotePlace> NoteHistory::Back(const std::optional<NotePlace>& here,
                                           const std::filesystem::path& root) {
  return Step(back_, forward_, here, root);
}

std::optional<NotePlace> NoteHistory::Forward(
    const std::optional<NotePlace>& here, const std::filesystem::path& root) {
  return Step(forward_, back_, here, root);
}

std::optional<NotePlace> NoteHistory::Step(Places& from, Places& to,
                                           const std::optional<NotePlace>& here,
                                           const std::filesystem::path& root) {
  const auto found =
      std::find_if(from.rbegin(), from.rend(), [&](const NotePlace& place) {
        return !(here && SameLine(place, *here)) && IsThere(root, place.id);
      });
  if (found == from.rend()) return std::nullopt;
  NotePlace place = std::move(*found);
  if (here) to.push_back(*here);
  // Notes in the trash may come back, so they keep their turn.
  for (auto passed = from.rbegin(); passed != found; ++passed) {
    if (!here || !SameLine(*passed, *here)) to.push_back(std::move(*passed));
  }
  from.erase(found.base() - 1, from.end());
  glanced_.reset();
  return place;
}

void NoteHistory::Rename(
    const std::vector<std::pair<std::string, std::string>>& moved) {
  for (auto* places : {&back_, &forward_}) {
    for (auto& place : *places) {
      const auto now =
          std::find_if(moved.begin(), moved.end(), [&](const auto& one) {
            return one.first == place.id;
          });
      if (now != moved.end()) place.id = now->second;
    }
  }
}

}  // namespace mandua
