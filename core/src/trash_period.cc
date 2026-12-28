#include "mandua/trash_period.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/trash.h"
#include "mandua/trash_view.h"

namespace mandua {
namespace {

namespace fs = std::filesystem;

constexpr const char* kFile = ".mandua/trash";

// What the file has: a line for each, with tabs between its parts.
struct Period {
  std::optional<int> days;
  // The last check.
  std::optional<Day> checked;
  // When each marked thing will be erased.
  std::map<std::string, Day> marks;
  // When those deleted at an unknown time were first seen.
  std::map<std::string, Day> since;
};

// Nothing if any of it makes no sense: then nothing can be erased.
std::optional<Period> Read(const fs::path& root) {
  std::ifstream stream(root / kFile, std::ios::binary);
  if (!stream) return std::nullopt;
  const std::string text{std::istreambuf_iterator<char>(stream), {}};
  if (stream.bad() || !text.ends_with('\n')) return std::nullopt;
  Period period;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::string_view line = rest.substr(0, rest.find('\n'));
    rest.remove_prefix(line.size() + 1);
    const auto tab = line.find('\t');
    if (tab == std::string_view::npos) return std::nullopt;
    const auto name = line.substr(0, tab);
    const auto value = line.substr(tab + 1);
    if (name == "days") {
      int days = 0;
      const auto* end = value.data() + value.size();
      const auto read = std::from_chars(value.data(), end, days);
      if (read.ec != std::errc() || read.ptr != end ||
          days < kFewestTrashDays || days > kMostTrashDays) {
        return std::nullopt;
      }
      period.days = days;
    } else if (name == "checked") {
      period.checked = ReadDay(value);
      if (!period.checked) return std::nullopt;
    } else if (name == "erase" || name == "since") {
      const auto second = value.find('\t');
      if (second == std::string_view::npos) return std::nullopt;
      const auto day = ReadDay(value.substr(second + 1));
      if (!day) return std::nullopt;
      auto& all = name == "erase" ? period.marks : period.since;
      all.insert_or_assign(std::string(value.substr(0, second)), *day);
    } else {
      return std::nullopt;
    }
  }
  if (!period.days) return std::nullopt;
  return period;
}

void Write(const fs::path& root, const Period& period) {
  std::string text = "days\t" + std::to_string(*period.days) + '\n';
  if (period.checked) text += "checked\t" + WriteDay(*period.checked) + '\n';
  for (const auto& [id, day] : period.marks) {
    text += "erase\t" + id + '\t' + WriteDay(day) + '\n';
  }
  for (const auto& [id, day] : period.since) {
    text += "since\t" + id + '\t' + WriteDay(day) + '\n';
  }
  fs::create_directories((root / kFile).parent_path());
  WriteFileAtomically(root / kFile, text);
}

}  // namespace

std::optional<int> TrashDays(const fs::path& root) {
  const auto period = Read(root);
  return period ? period->days : std::nullopt;
}

void SetTrashDays(const fs::path& root, std::optional<int> days) {
  if (!days) {
    std::error_code error;
    fs::remove(root / kFile, error);
    if (error) throw fs::filesystem_error(kFile, error);
    return;
  }
  if (*days < kFewestTrashDays || *days > kMostTrashDays) {
    throw std::invalid_argument(
        Tr("From {0} to {1} days", kFewestTrashDays, kMostTrashDays));
  }
  Period period = Read(root).value_or(Period{});
  if (period.days == days) return;
  period.days = days;
  period.marks.clear();
  Write(root, period);
}

std::size_t CheckTrash(const fs::path& root, Day today) {
  // A clock that was never set.
  if (today.year() < std::chrono::year(2026)) return 0;
  auto period = Read(root);
  if (!period) return 0;
  // The clock was ahead, so what was worked out then means nothing.
  if (period->checked && *period->checked > today) {
    period->marks.clear();
    period->since.clear();
  }
  Period next;
  next.days = period->days;
  next.checked = today;
  std::vector<std::string> doomed;
  for (const auto& thing : ListTrash(root)) {
    Day since = today;
    if (thing.deleted) {
      since = LocalTime(*thing.deleted).day;
    } else {
      const auto seen = period->since.find(thing.id);
      if (seen != period->since.end()) since = seen->second;
      next.since.emplace(thing.id, since);
    }
    const Day end = AddDays(since, *period->days);
    const auto mark = period->marks.find(thing.id);
    if (mark != period->marks.end()) {
      next.marks.insert(*mark);
      if (mark->second <= today && end <= today) doomed.push_back(thing.id);
    } else if (DaysBetween(today, end) <= kFewestTrashDays) {
      next.marks.emplace(thing.id,
                         std::max(end, AddDays(today, kFewestTrashDays)));
    }
  }
  // Written first: if it cannot be, nothing is erased.
  Write(root, next);
  std::size_t count = 0;
  for (const auto& id : doomed) {
    // Another app may have changed it meanwhile.
    const auto now = Read(root);
    if (!now || now->days != next.days || !now->marks.contains(id)) break;
    if (EraseFromTrash(root, id)) ++count;
  }
  return count;
}

DailyTrashCheck::DailyTrashCheck(fs::path root) : root_(std::move(root)) {}

DailyTrashCheck::~DailyTrashCheck() {
  if (worker_.joinable()) worker_.join();
}

void DailyTrashCheck::Tick() {
  const Day today = Now().day;
  if (checked_ == today) return;
  checked_ = today;
  if (worker_.joinable()) worker_.join();
  worker_ = std::thread([root = root_, today] {
    try {
      const std::lock_guard lock(FilesMutex());
      CheckTrash(root, today);
    } catch (const std::exception&) {
      // Then things stay until another day, which harms nobody.
    }
  });
}

std::map<std::string, Day> TrashMarks(const fs::path& root) {
  auto period = Read(root);
  return period ? std::move(period->marks) : std::map<std::string, Day>{};
}

std::vector<std::optional<int>> UsualTrashDays() {
  return {std::nullopt, 7, 30, 90, 365};
}

std::string TrashDaysName(std::optional<int> days) {
  if (!days) return Tr("Only when I say so");
  if (*days == 365) return Tr("After a year");
  return Tr("After {0} days", *days);
}

std::string AboutTrashDays(std::optional<int> days) {
  if (!days) return Tr("Nothing in the trash is erased by itself.");
  if (*days == 365) {
    return Tr(
        "Things in the trash are erased after a year, with a week's notice.");
  }
  return Tr(
      "Things in the trash are erased after {0} days, with a week's notice.",
      *days);
}

std::string AboutTrashMarks(const std::map<std::string, Day>& marks) {
  if (marks.empty()) return {};
  Day first = marks.begin()->second;
  for (const auto& [id, day] : marks) first = std::min(first, day);
  return Trn(marks.size(),
             "{0} thing will be erased, not before {1}. Until then, a longer "
             "time saves it.",
             "{0} things will be erased, none before {1}. Until then, a longer "
             "time saves them.",
             FullDate({first, {}}));
}

}  // namespace mandua
