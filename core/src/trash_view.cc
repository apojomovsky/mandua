#include "mandua/trash_view.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <system_error>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/tasks.h"
#include "mandua/text.h"

namespace mandua {
namespace {

namespace fs = std::filesystem;
using Kind = TrashRow::Kind;

constexpr std::string_view kNote = ".md";
// A folder with more is not listed whole.
constexpr std::size_t kListed = 500;

Kind KindOf(const Trashed& thing) {
  if (thing.folder) return Kind::kFolder;
  const std::string_view path = thing.path;
  if (path.ends_with(kNote)) {
    return IsTaskList(path.substr(0, path.size() - kNote.size())) ? Kind::kList
                                                                  : Kind::kNote;
  }
  std::string end(path.substr(std::min(path.rfind('.'), path.size())));
  std::transform(end.begin(), end.end(), end.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  for (const char* picture :
       {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg"}) {
    if (end == picture) return Kind::kPicture;
  }
  return Kind::kFile;
}

std::string Utf8(const fs::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

std::string ListFolder(const fs::path& folder) {
  std::vector<std::string> names;
  std::error_code error;
  for (fs::recursive_directory_iterator it(folder, error), end;
       !error && it != end; it.increment(error)) {
    if (it->is_directory(error) || it->is_symlink(error)) continue;
    auto name = Utf8(it->path().lexically_relative(folder));
    if (!IsSafeRelativePath(name)) continue;
    if (name.ends_with(kNote)) name.resize(name.size() - kNote.size());
    names.push_back(std::move(name));
  }
  if (names.empty()) return Tr("The folder is empty");
  std::sort(names.begin(), names.end(),
            [](const std::string& a, const std::string& b) {
              return FoldLetters(a).letters < FoldLetters(b).letters;
            });
  std::string text;
  for (std::size_t i = 0; i < std::min(names.size(), kListed); ++i) {
    text += "- " + Literal(names[i]) + '\n';
  }
  if (names.size() > kListed) {
    text += '\n' + Tr("And {0} more", names.size() - kListed) + '\n';
  }
  return text;
}

}  // namespace

Moment LocalTime(std::chrono::sys_seconds when) {
  return MomentOf(std::chrono::floor<std::chrono::minutes>(when));
}

std::vector<TrashRow> TrashRows(const std::vector<Trashed>& things,
                                const Moment& now, std::string_view query) {
  const auto needle = FoldLetters(query).letters;
  std::vector<TrashRow> rows;
  std::string heading;
  for (const Trashed& thing : things) {
    if (!needle.empty() &&
        FoldLetters(thing.path).letters.find(needle) == std::u32string::npos) {
      continue;
    }
    TrashRow row;
    row.kind = KindOf(thing);
    row.thing = thing;
    const auto slash = thing.path.rfind('/');
    if (slash != std::string::npos) row.place = thing.path.substr(0, slash);
    row.title =
        slash == std::string::npos ? thing.path : thing.path.substr(slash + 1);
    if (row.kind == Kind::kNote || row.kind == Kind::kList) {
      row.title.resize(row.title.size() - kNote.size());
    }
    if (row.kind == Kind::kList) {
      row.title =
          TaskListName(thing.path.substr(0, thing.path.size() - kNote.size()));
      row.place.clear();
    }
    std::string group = Tr("Before this version");
    if (thing.deleted) {
      const Moment when = LocalTime(*thing.deleted);
      const int ago = DaysBetween(when.day, now.day);
      const std::string day = ShortDay(when.day);
      const auto space = day.find(' ');
      if (ago <= 0) {
        group = Tr("Today");
        row.when = WriteTime(when.time);
      } else if (ago < 7) {
        group = Tr("Last 7 days");
        row.when = day.substr(0, space);
      } else {
        group = Tr("Before that");
        row.when = day.substr(space + 1);
        if (when.day.year() != now.day.year()) {
          row.when += " " + std::to_string(static_cast<int>(when.day.year()));
        }
      }
    }
    if (thing.leaves) {
      const int left = std::max(DaysBetween(now.day, *thing.leaves), 0);
      row.when = left == 0 ? Tr("Last day")
                           : Trn(left, "{0} day left", "{0} days left");
    }
    if (group != heading) {
      TrashRow title;
      title.title = heading = group;
      rows.push_back(std::move(title));
    }
    rows.push_back(std::move(row));
  }
  return rows;
}

std::vector<std::string> AboutTrashed(const TrashRow& row) {
  std::vector<std::string> about;
  if (row.kind == Kind::kList) {
    about.push_back(Tr("List of tasks"));
  } else {
    about.push_back(row.place.empty() ? Tr("Was in no folder")
                                      : Tr("Was in {0}", row.place));
  }
  if (row.thing.deleted) {
    const Moment when = LocalTime(*row.thing.deleted);
    const auto date = FullDate({when.day, when.time});
    about.push_back(row.thing.elsewhere
                        ? Tr("Deleted on another device, arrived on {0}", date)
                        : Tr("Deleted on {0}", date));
  }
  if (row.thing.leaves) {
    about.push_back(
        Tr("Will be erased on {0}", FullDate({*row.thing.leaves, {}})));
  }
  return about;
}

fs::path PathInTrash(const fs::path& root, const Trashed& thing) {
  return root / ".trash" / fs::path(thing.id) / "files" /
         PathFromUtf8(thing.path);
}

std::string ReadTrashed(const fs::path& root, const TrashRow& row) {
  const auto path = PathInTrash(root, row.thing);
  std::error_code error;
  if (!fs::exists(fs::symlink_status(path, error))) {
    return Tr("It is no longer in the trash");
  }
  switch (row.kind) {
    case Kind::kFolder:
      return ListFolder(path);
    case Kind::kNote:
    case Kind::kList: {
      std::ifstream stream(path, std::ios::binary);
      std::string text{std::istreambuf_iterator<char>(stream), {}};
      return IsValidUtf8(text) ? text : Tr("This file is not UTF-8 text");
    }
    case Kind::kPicture:
      return "![](<" + row.title + ">)";
    default:
      return Literal(row.title);
  }
}

std::string Literal(std::string_view text) {
  std::string literal;
  for (const char c : text) {
    if (std::string_view("\\`*_[]<>#&!|~$=").find(c) !=
        std::string_view::npos) {
      literal += '\\';
    }
    literal += c;
  }
  return literal;
}

std::string AboutRestored(const Trashed& thing,
                          const std::optional<Restored>& restored) {
  if (!restored) return Tr("It is no longer in the trash");
  if (restored->already) return Tr("It was already back: {0}", restored->path);
  const auto kind = KindOf(thing);
  const bool note = kind == Kind::kNote || kind == Kind::kList;
  const auto was = note ? thing.path.substr(0, thing.path.size() - kNote.size())
                        : thing.path;
  if (restored->path != was) {
    return Tr("Restored as {0}, because another one has its name",
              restored->path);
  }
  return Tr("Restored {0}", restored->path);
}

std::string ThingCount(std::size_t count) {
  return Trn(count, "{0} thing", "{0} things");
}

}  // namespace mandua
