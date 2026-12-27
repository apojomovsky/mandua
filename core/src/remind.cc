#include "mandua/remind.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <utility>

#include "mandua/dates.h"
#include "mandua/language.h"

namespace mandua {
namespace {

constexpr std::string_view kRemind = "remind:";
constexpr std::string_view kNo = "no";
constexpr int kHour = 60;
constexpr int kDay = 24 * kHour;
constexpr int kWeek = 7 * kDay;
constexpr std::size_t kMostDigits = 3;

std::string Length(std::chrono::minutes amount) {
  const auto minutes = static_cast<std::size_t>(amount.count());
  if (minutes % kWeek == 0) {
    return Trn(minutes / kWeek, "1 week", "{0} weeks");
  }
  if (minutes % kDay == 0) return Trn(minutes / kDay, "1 day", "{0} days");
  if (minutes % kHour == 0) return Trn(minutes / kHour, "1 hour", "{0} hours");
  return Tr("{0} min", minutes);
}

std::vector<Remind> One(std::string_view word) {
  if (word == kNo) return {Remind{}};
  if (const auto time = ReadTime(word)) {
    return {Remind{Remind::Kind::kAt, *time}};
  }
  if (word.size() < 2 || word.size() > kMostDigits + 1) return {};
  const char* end = word.data() + word.size() - 1;
  int count = 0;
  const auto read = std::from_chars(word.data(), end, count);
  if (read.ec != std::errc() || read.ptr != end || count < 0) return {};
  const char unit = word.back();
  if (unit != 'm' && unit != 'h' && unit != 'd' && unit != 'w') return {};
  const int minutes = unit == 'm'   ? 1
                      : unit == 'h' ? kHour
                      : unit == 'd' ? kDay
                                    : kWeek;
  return {Remind{Remind::Kind::kBefore, std::chrono::minutes(count * minutes)}};
}

std::string Written(const Remind& remind) {
  if (remind.kind == Remind::Kind::kNever) return std::string(kNo);
  if (remind.kind == Remind::Kind::kAt) return WriteTime(remind.amount);
  const auto minutes = remind.amount.count();
  if (minutes == 0) return "0m";
  if (minutes % kWeek == 0) return std::to_string(minutes / kWeek) + "w";
  if (minutes % kDay == 0) return std::to_string(minutes / kDay) + "d";
  if (minutes % kHour == 0) return std::to_string(minutes / kHour) + "h";
  return std::to_string(minutes) + "m";
}

}  // namespace

Reminds Ordered(Reminds reminds) {
  std::sort(reminds.begin(), reminds.end(), [](const auto& a, const auto& b) {
    return std::pair(a.kind, a.amount) < std::pair(b.kind, b.amount);
  });
  reminds.erase(std::unique(reminds.begin(), reminds.end()), reminds.end());
  return reminds;
}

Reminds ReadReminds(std::string_view word) {
  if (!word.starts_with(kRemind)) return {};
  word.remove_prefix(kRemind.size());
  Reminds all;
  for (std::size_t begin = 0; begin <= word.size();) {
    const auto end = std::min(word.find(',', begin), word.size());
    const auto one = One(word.substr(begin, end - begin));
    if (one.empty()) return {};
    all.push_back(one.front());
    begin = end + 1;
  }
  all = Ordered(std::move(all));
  // Never cannot be one of several.
  const bool never = all.back().kind == Remind::Kind::kNever;
  return never && all.size() > 1 ? Reminds{} : all;
}

std::string WriteReminds(const Reminds& reminds) {
  std::string word(kRemind);
  for (const Remind& one : reminds) {
    if (word.size() > kRemind.size()) word += ',';
    word += Written(one);
  }
  return word;
}

std::string RemindName(const Reminds& reminds) {
  if (reminds.size() > 1) {
    return Trn(reminds.size(), "1 reminder", "{0} reminders");
  }
  const Remind one = reminds.empty() ? Remind{} : reminds.front();
  switch (one.kind) {
    case Remind::Kind::kBefore:
      return one.amount.count() == 0
                 ? Tr("reminds at the time")
                 : Tr("reminds {0} before", Length(one.amount));
    case Remind::Kind::kAt:
      return Tr("reminds at {0}", WriteTime(one.amount));
    case Remind::Kind::kNever:
      break;
  }
  return Tr("no reminder");
}

std::string ShortRemind(const Remind& remind) {
  switch (remind.kind) {
    case Remind::Kind::kBefore:
      return remind.amount.count() == 0 ? Tr("At the time")
                                        : Length(remind.amount);
    case Remind::Kind::kAt:
      return Tr("At {0}", WriteTime(remind.amount));
    case Remind::Kind::kNever:
      break;
  }
  return Tr("No");
}

}  // namespace mandua
