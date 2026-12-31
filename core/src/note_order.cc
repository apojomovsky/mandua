#include "mandua/note_order.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <unordered_map>

#include "mandua/text.h"

namespace mandua {
namespace {

bool IsDigit(char32_t letter) {
  return letter >= U'0' && letter <= U'9';
}

// Whether a letter, which was folded to an n, is an ñ.
bool IsEnye(std::string_view letter) {
  return letter == "ñ" || letter == "Ñ" || letter == "n\u0303" ||
         letter == "N\u0303";
}

// Letters to compare instead of a name, so that they read in order.
std::u32string KeyOf(std::string_view name) {
  const FoldedText folded = FoldLetters(name);
  const auto& letters = folded.letters;
  std::u32string key;
  key.reserve(letters.size() + 2);
  for (std::size_t i = 0; i < letters.size();) {
    if (!IsDigit(letters[i])) {
      // Twice, so that ñ fits between n and o.
      char32_t place = letters[i] * 2;
      const auto from = folded.starts[i];
      if (letters[i] == U'n' &&
          IsEnye(name.substr(from, folded.starts[i + 1] - from))) {
        ++place;
      }
      key += place;
      ++i;
      continue;
    }
    std::size_t end = i;
    while (end < letters.size() && IsDigit(letters[end])) ++end;
    while (i + 1 < end && letters[i] == U'0') ++i;
    // A longer number is larger.
    key += U'0' * 2;
    key += static_cast<char32_t>(end - i);
    key.append(letters, i, end - i);
    i = end;
  }
  return key;
}

class Sorter {
 public:
  Sorter(NoteOrder order, const NoteDates& dates)
      : dates_(dates),
        by_date_(order == NoteOrder::kNewest || order == NoteOrder::kOldest),
        backwards_(order == NoteOrder::kNameBackwards ||
                   order == NoteOrder::kOldest) {}

  // Works out the keys of the parts of an identifier.
  void Learn(std::string_view id) {
    for (std::size_t start = 0; start < id.size();) {
      const auto end = std::min(id.find('/', start), id.size());
      const auto part = id.substr(start, end - start);
      if (const auto [at, added] = keys_.try_emplace(part); added) {
        at->second = KeyOf(part);
      }
      start = end + 1;
    }
  }

  bool operator()(std::string_view left, std::string_view right) const {
    for (std::size_t start = 0;;) {
      const auto left_end = left.find('/', start);
      const auto right_end = right.find('/', start);
      const bool folder = left_end != std::string_view::npos;
      if (folder != (right_end != std::string_view::npos)) return folder;
      const auto left_part = left.substr(start, left_end - start);
      const auto right_part = right.substr(start, right_end - start);
      if (left_part != right_part) {
        const auto end = [folder](std::size_t slash) {
          return folder ? slash + 1 : slash;
        };
        return Before(left.substr(0, end(left_end)), left_part,
                      right.substr(0, end(right_end)), right_part);
      }
      if (!folder) return false;
      start = left_end + 1;
    }
  }

 private:
  bool Before(std::string_view left, std::string_view left_name,
              std::string_view right, std::string_view right_name) const {
    if (!by_date_) {
      return backwards_ ? NameBefore(right_name, left_name)
                        : NameBefore(left_name, right_name);
    }
    const auto one = DateOf(left);
    const auto other = DateOf(right);
    if (one.has_value() != other.has_value()) return one.has_value();
    if (one != other) return backwards_ ? *one < *other : *one > *other;
    return NameBefore(left_name, right_name);
  }

  bool NameBefore(std::string_view left, std::string_view right) const {
    const auto& one = keys_.at(left);
    const auto& other = keys_.at(right);
    if (one != other) return one < other;
    // They read the same: fewer zeros, and then the bytes, decide.
    if (left.size() != right.size()) return left.size() < right.size();
    return left < right;
  }

  std::optional<std::filesystem::file_time_type> DateOf(
      std::string_view path) const {
    const auto at = dates_.find(path);
    if (at == dates_.end()) return std::nullopt;
    return at->second;
  }

  const NoteDates& dates_;
  bool by_date_;
  bool backwards_;
  std::unordered_map<std::string_view, std::u32string> keys_;
};

}  // namespace

const NoteOrderChoice& NoteOrderOf(std::string_view key) {
  const auto* const found =
      std::find_if(std::begin(kNoteOrders), std::end(kNoteOrders),
                   [key](const NoteOrderChoice& each) {
                     return key == each.key;
                   });
  return found == std::end(kNoteOrders) ? kNoteOrders[0] : *found;
}

void DateFolders(NoteDates& dates) {
  NoteDates folders;
  for (const auto& [id, date] : dates) {
    for (auto slash = id.find('/'); slash != std::string::npos;
         slash = id.find('/', slash + 1)) {
      const auto path = std::string_view(id).substr(0, slash + 1);
      if (const auto at = folders.find(path); at == folders.end()) {
        folders.emplace(path, date);
      } else {
        at->second = std::max(at->second, date);
      }
    }
  }
  dates.merge(folders);
}

void SortNotes(std::vector<std::string>& ids, NoteOrder order,
               const NoteDates& dates) {
  Sorter sorter(order, dates);
  // The keys look into the texts, so what is moved is where those are.
  std::vector<std::string_view> sorted(ids.begin(), ids.end());
  for (const auto id : sorted) sorter.Learn(id);
  std::sort(sorted.begin(), sorted.end(), std::cref(sorter));
  ids = std::vector<std::string>(sorted.begin(), sorted.end());
}

}  // namespace mandua
