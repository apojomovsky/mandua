#include "mandua/note_order.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <unordered_map>
#include <utility>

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

// A folder or the name of a note, with all that decides its place.
struct Part {
  std::string_view name;
  const std::u32string* key;
  std::optional<std::filesystem::file_time_type> date;
};

struct Entry {
  std::string_view id;
  // Its folders, and the note.
  std::vector<Part> parts;
};

// Prepares everything once, as looking it up in each comparison is slow.
class Reader {
 public:
  explicit Reader(const NoteDates* dates) : dates_(dates) {}

  Entry Read(std::string_view id) {
    Entry entry{id, {}};
    for (std::size_t start = 0;;) {
      const auto end = id.find('/', start);
      const bool folder = end != std::string_view::npos;
      const auto name = id.substr(start, folder ? end - start : end);
      const auto [at, added] = keys_.try_emplace(name);
      if (added) at->second = KeyOf(name);
      entry.parts.push_back(
          {name, &at->second, DateOf(id.substr(0, folder ? end + 1 : end))});
      if (!folder) return entry;
      start = end + 1;
    }
  }

 private:
  std::optional<std::filesystem::file_time_type> DateOf(
      std::string_view path) const {
    if (dates_ == nullptr) return std::nullopt;
    const auto at = dates_->find(path);
    if (at == dates_->end()) return std::nullopt;
    return at->second;
  }

  // Null if they do not matter.
  const NoteDates* dates_;
  // Its keys stay in place as it grows.
  std::unordered_map<std::string_view, std::u32string> keys_;
};

bool NameBefore(const Part& left, const Part& right) {
  if (left.key != right.key) {
    if (const auto order = left.key->compare(*right.key)) return order < 0;
  }
  // They read the same: fewer zeros, and then the bytes, decide.
  if (left.name.size() != right.name.size()) {
    return left.name.size() < right.name.size();
  }
  return left.name < right.name;
}

// Nothing if they have the same name and date.
std::optional<bool> PartBefore(const Part& one, const Part& other, bool by_date,
                               bool backwards) {
  if (one.date.has_value() != other.date.has_value()) {
    return one.date.has_value();
  }
  if (one.date != other.date) {
    return backwards ? *one.date < *other.date : *one.date > *other.date;
  }
  if (one.name == other.name) return std::nullopt;
  // The same date does not turn the names around.
  return backwards && !by_date ? NameBefore(other, one)
                               : NameBefore(one, other);
}

bool Before(const Entry& left, const Entry& right, bool by_date,
            bool backwards) {
  for (std::size_t i = 0;; ++i) {
    const bool folder = i + 1 < left.parts.size();
    if (folder != (i + 1 < right.parts.size())) return folder;
    const auto& one = left.parts[i];
    const auto& other = right.parts[i];
    if (one.name == other.name) {
      if (!folder) return false;
      continue;
    }
    return PartBefore(one, other, by_date, backwards).value_or(false);
  }
}

// As if they all were in one folder.
bool FlatBefore(const Entry& left, const Entry& right, bool by_date,
                bool backwards) {
  const auto before =
      PartBefore(left.parts.back(), right.parts.back(), by_date, backwards);
  return before ? *before : left.id < right.id;
}

using Comparison = bool (*)(const Entry&, const Entry&, bool, bool);

void Sort(std::vector<std::string>& ids, NoteOrder order,
          const NoteDates& dates, Comparison before) {
  const bool by_date =
      order == NoteOrder::kNewest || order == NoteOrder::kOldest;
  const bool backwards =
      order == NoteOrder::kNameBackwards || order == NoteOrder::kOldest;
  Reader reader(by_date ? &dates : nullptr);
  std::vector<Entry> entries;
  entries.reserve(ids.size());
  for (const auto& id : ids) entries.push_back(reader.Read(id));
  std::sort(entries.begin(), entries.end(),
            [&](const Entry& left, const Entry& right) {
              return before(left, right, by_date, backwards);
            });
  std::vector<std::string> sorted;
  sorted.reserve(ids.size());
  for (const auto& entry : entries) sorted.emplace_back(entry.id);
  ids = std::move(sorted);
}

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
  Sort(ids, order, dates, Before);
}

void SortWithoutFolders(std::vector<std::string>& ids, NoteOrder order,
                        const NoteDates& dates) {
  Sort(ids, order, dates, FlatBefore);
}

}  // namespace mandua
