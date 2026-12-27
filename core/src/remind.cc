#include "mandua/remind.h"

#include <charconv>
#include <cstddef>

#include "mandua/dates.h"
#include "mandua/language.h"

namespace mandua {
namespace {

constexpr std::string_view kRemind = "remind:";
constexpr std::string_view kNo = "no";
constexpr int kHour = 60;
constexpr int kDay = 24 * kHour;
constexpr std::size_t kMostDigits = 3;

std::string Length(std::chrono::minutes amount) {
  const auto minutes = static_cast<std::size_t>(amount.count());
  if (minutes % kDay == 0) return Trn(minutes / kDay, "1 day", "{0} days");
  if (minutes % kHour == 0) return Trn(minutes / kHour, "1 hour", "{0} hours");
  return Tr("{0} min", minutes);
}

}  // namespace

std::optional<Remind> ReadRemind(std::string_view word) {
  if (!word.starts_with(kRemind)) return std::nullopt;
  word.remove_prefix(kRemind.size());
  if (word == kNo) return Remind{};
  if (const auto time = ReadTime(word)) {
    return Remind{Remind::Kind::kAt, *time};
  }
  if (word.size() < 2 || word.size() > kMostDigits + 1) return std::nullopt;
  const char* end = word.data() + word.size() - 1;
  int count = 0;
  const auto read = std::from_chars(word.data(), end, count);
  if (read.ec != std::errc() || read.ptr != end || count < 1) {
    return std::nullopt;
  }
  const char unit = word.back();
  if (unit != 'm' && unit != 'h' && unit != 'd') return std::nullopt;
  const int minutes = unit == 'm' ? 1 : unit == 'h' ? kHour : kDay;
  return Remind{Remind::Kind::kBefore, std::chrono::minutes(count * minutes)};
}

std::string WriteRemind(const Remind& remind) {
  std::string word(kRemind);
  if (remind.kind == Remind::Kind::kNever) return word + std::string(kNo);
  if (remind.kind == Remind::Kind::kAt) return word + WriteTime(remind.amount);
  const auto minutes = remind.amount.count();
  if (minutes % kDay == 0) return word + std::to_string(minutes / kDay) + "d";
  if (minutes % kHour == 0) return word + std::to_string(minutes / kHour) + "h";
  return word + std::to_string(minutes) + "m";
}

std::string RemindName(const Remind& remind) {
  switch (remind.kind) {
    case Remind::Kind::kBefore:
      return Tr("reminds {0} before", Length(remind.amount));
    case Remind::Kind::kAt:
      return Tr("reminds at {0}", WriteTime(remind.amount));
    case Remind::Kind::kNever:
      break;
  }
  return Tr("no reminder");
}

std::string ShortRemind(const Remind& remind) {
  switch (remind.kind) {
    case Remind::Kind::kBefore:
      return Length(remind.amount);
    case Remind::Kind::kAt:
      return Tr("At {0}", WriteTime(remind.amount));
    case Remind::Kind::kNever:
      break;
  }
  return Tr("No");
}

}  // namespace mandua
