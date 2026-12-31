#include "sync/versions.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <limits>
#include <stdexcept>

#include "mandua/language.h"

#include "sync/crypto.h"

namespace mandua::sync {

Versions Versions::Read(std::string_view text) {
  Versions versions;
  while (!text.empty()) {
    const auto line = text.substr(0, text.find('\n'));
    const auto colon = line.find(':');
    std::int64_t count = 0;
    const auto* end = line.data() + line.size();
    if (line.size() == text.size() || colon == 0 ||
        colon == std::string_view::npos ||
        std::from_chars(line.data() + colon + 1, end, count).ptr != end ||
        count <= 0) {
      throw std::runtime_error(
          Tr("Your always-on device sent something that cannot be read"));
    }
    versions.last_[std::string(line.substr(0, colon))] = count;
    text.remove_prefix(line.size() + 1);
  }
  return versions;
}

Versions Versions::Uncounted(std::string_view hash) {
  Versions versions;
  versions.last_["=" + Hex(hash)] = 1;
  return versions;
}

bool Versions::Include(const Versions& other) const {
  return std::all_of(other.last_.begin(), other.last_.end(),
                     [this](const auto& each) {
                       const auto at = last_.find(each.first);
                       return at != last_.end() && at->second >= each.second;
                     });
}

Versions Versions::With(const Versions& other) const {
  auto both = *this;
  for (const auto& [device, count] : other.last_) {
    auto& last = both.last_[device];
    last = std::max(last, count);
  }
  return both;
}

Versions Versions::Changed(const std::string& device) const {
  // The time only keeps a folder that was restored from giving a number twice.
  const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count();
  auto next = *this;
  // Another device may have written the highest number for this one. It goes on
  // under one more name, which still includes all that there was.
  auto name = device;
  while (Last(name) == std::numeric_limits<std::int64_t>::max()) name += '+';
  next.last_[name] = std::max<std::int64_t>(Last(name) + 1, now);
  return next;
}

std::int64_t Versions::Last(const std::string& name) const {
  const auto at = last_.find(name);
  return at == last_.end() ? 0 : at->second;
}

std::string Versions::Since(const Versions& before) const {
  std::string who;
  for (const auto& [device, count] : last_) {
    if (count <= before.Last(device)) continue;
    if (!who.empty()) return {};
    who = device;
  }
  return who;
}

std::string Versions::Text() const {
  std::string text;
  for (const auto& [device, count] : last_) {
    text += device + ":" + std::to_string(count) + "\n";
  }
  return text;
}

}  // namespace mandua::sync
