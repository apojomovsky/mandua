#include "mandua/note_names.h"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>

#include "mandua/files.h"
#include "mandua/markdown.h"
#include "mandua/note_versions.h"
#include "mandua/tasks.h"

namespace mandua {
namespace {

// The last folders of a path, or all of them.
std::string_view LastFolders(std::string_view folder, std::size_t count) {
  std::size_t at = folder.size();
  while (count-- > 0) {
    at = at == 0 ? std::string_view::npos : folder.rfind('/', at - 1);
    if (at == std::string_view::npos) return folder;
  }
  return folder.substr(at + 1);
}

constexpr std::size_t kLongestName = 60;
// A file may have 255, and this one may need an ending.
constexpr std::size_t kMostBytes = 180;

void AddText(const std::vector<markdown::Block>& blocks, std::string& text) {
  for (const auto& block : blocks) {
    for (const auto& span : block.spans) text += span.text;
    text += ' ';
    AddText(block.children, text);
  }
}

// What a line says, without its marks.
std::string Words(std::string_view line) {
  const auto tasks = TasksIn(line);
  if (!tasks.empty()) line = tasks.front().title;
  std::string text;
  AddText(markdown::Parse(line), text);
  return text;
}

// Without what a file or a link cannot have, and with single spaces.
std::string OnlyUsable(std::string_view text) {
  std::string name;
  for (const char c : text) {
    const bool control = static_cast<unsigned char>(c) < 0x20 || c == 0x7f;
    if (!control &&
        std::string_view(" /\\<>:\"|?*[]").find(c) == std::string_view::npos) {
      name += c;
    } else if (!name.empty() && name.back() != ' ') {
      name += ' ';
    }
  }
  return name;
}

void TrimName(std::string& name) {
  name.erase(0, name.find_first_not_of(" ."));
  name.resize(name.find_last_not_of(" .") + 1);
}

// Cuts a name that is too long, between words if it can.
void Shorten(std::string& name) {
  const FoldedText folded = FoldLetters(name);
  std::size_t end = 0;
  std::size_t count = 0;
  for (std::size_t i = 0; i < folded.letters.size(); ++i) {
    const auto next = folded.starts[i + 1];
    // Marks over a letter go with it, and so do emojis that are joined.
    const bool joined = ColumnsOf(std::string_view(name).substr(
                            folded.starts[i], next - folded.starts[i])) == 0;
    if (!joined) {
      if (count == kLongestName) break;
      ++count;
    }
    if (next > kMostBytes) break;
    end = next;
  }
  if (end == name.size()) return;
  // A single long word is cut anyway.
  const auto space = name.rfind(' ', end);
  name.resize(space != std::string::npos && space > end / 2 ? space : end);
}

}  // namespace

std::vector<std::string> NamesApart(const std::vector<std::string>& ids) {
  std::map<std::string_view, std::set<std::string_view>> folders;
  const auto split = [](std::string_view id) {
    const auto slash = id.rfind('/');
    return slash == std::string_view::npos
               ? std::pair(id, std::string_view())
               : std::pair(id.substr(slash + 1), id.substr(0, slash));
  };
  for (const auto& id : ids) {
    const auto [name, folder] = split(id);
    folders[name].insert(folder);
  }
  std::vector<std::string> names;
  names.reserve(ids.size());
  for (const auto& id : ids) {
    const auto [name, folder] = split(id);
    names.emplace_back(name);
    const auto& all = folders[name];
    if (all.size() < 2 || folder.empty()) continue;
    std::string_view shown;
    for (std::size_t count = 1; shown.size() < folder.size(); ++count) {
      shown = LastFolders(folder, count);
      if (std::ranges::count_if(all, [&](std::string_view other) {
            return LastFolders(other, count) == shown;
          }) == 1) {
        break;
      }
    }
    names.back().append(" — ").append(shown);
  }
  return names;
}

std::vector<Span> CutMarks(const std::vector<Span>& marks, Span cut,
                           std::size_t length) {
  std::vector<Span> left;
  const auto add = [&left](std::size_t begin, std::size_t end) {
    if (begin < end) left.push_back({begin, end});
  };
  const std::size_t after = cut.begin + length;
  for (const auto& mark : marks) {
    add(mark.begin, std::min(mark.end, cut.begin));
    if (mark.end > cut.end) {
      add(std::max(mark.begin, cut.end) - cut.end + after,
          mark.end - cut.end + after);
    }
  }
  return left;
}

TextName NameFromText(std::string_view text) {
  while (!text.empty()) {
    const auto end = std::min(text.find('\n'), text.size());
    std::string name = OnlyUsable(Words(text.substr(0, end)));
    const bool finished = end < text.size();
    text.remove_prefix(finished ? end + 1 : end);
    TrimName(name);
    // Punctuation alone says nothing.
    if (CountWords(name) == 0) continue;
    Shorten(name);
    TrimName(name);
    // It would pass for a version of another note.
    while (SharedName(name) != name) name[name.rfind('-')] = ' ';
    if (!AllowedOnWindows(name)) {
      std::replace(name.begin(), name.end(), '.', ' ');
      std::replace(name.begin(), name.end(), '~', ' ');
      if (!AllowedOnWindows(name)) name += " 1";
    }
    return {std::move(name), finished};
  }
  return {};
}

}  // namespace mandua
