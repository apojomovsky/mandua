#include "mandua/pane_layout.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string_view>

#include "mandua/files.h"

namespace mandua {
namespace {

// Far more than fits on a screen; bounds recursion on damaged files.
constexpr int kMaxDepth = 64;

std::filesystem::path SessionFile(const std::filesystem::path& root) {
  return root / ".mandua/session";
}

bool Contains(const std::vector<std::string>& notes, const std::string& id) {
  return std::find(notes.begin(), notes.end(), id) != notes.end();
}

// The shown note is listed again after all the tabs.
void AddLine(PaneLayout& pane, const std::string& id) {
  if (!Contains(pane.notes, id)) pane.notes.push_back(id);
  pane.shown = id;
}

bool HasNote(const PaneLayout& layout, const std::string& id) {
  return Contains(layout.notes, id) ||
         std::any_of(layout.parts.begin(), layout.parts.end(),
                     [&](const PaneLayout& part) {
                       return HasNote(part, id);
                     });
}

PaneLayout* PaneWith(PaneLayout& layout, const std::string& id) {
  if (Contains(layout.notes, id)) return &layout;
  for (auto& part : layout.parts) {
    if (auto* pane = PaneWith(part, id)) return pane;
  }
  return nullptr;
}

PaneLayout& FirstPane(PaneLayout& layout) {
  return layout.parts.empty() ? layout : FirstPane(layout.parts.front());
}

// Leaves out notes, and panes without any; false if nothing remains.
bool Keep(PaneLayout& layout, const std::vector<std::string>& notes) {
  if (layout.kind == PaneLayout::Kind::kTabs) {
    std::erase_if(layout.notes, [&](const std::string& id) {
      return !Contains(notes, id);
    });
    if (!Contains(layout.notes, layout.shown)) {
      layout.shown = layout.notes.empty() ? "" : layout.notes.back();
    }
    return !layout.notes.empty();
  }
  std::erase_if(layout.parts, [&](PaneLayout& part) {
    return !Keep(part, notes);
  });
  if (layout.parts.empty()) {
    layout = {};
    return false;
  }
  if (layout.parts.size() == 1) {
    PaneLayout only = std::move(layout.parts.front());
    layout = std::move(only);
  }
  return true;
}

class Parser {
 public:
  explicit Parser(const std::vector<std::string>& lines) : lines_(lines) {}

  // Fails if the lines are not exactly one arrangement.
  std::optional<Session> Parse() {
    auto layout = Part(0);
    if (!layout) return std::nullopt;
    Session session{std::move(*layout), ""};
    constexpr std::string_view focused = ".focused ";
    if (next_ < lines_.size() && lines_[next_].starts_with(focused)) {
      session.focused = lines_[next_++].substr(focused.size());
    }
    if (next_ != lines_.size()) return std::nullopt;
    if (!HasNote(session.layout, session.focused)) {
      session.focused = FirstPane(session.layout).shown;
    }
    return session;
  }

 private:
  std::optional<PaneLayout> Part(int depth) {
    if (depth > kMaxDepth || next_ == lines_.size()) return std::nullopt;
    const std::string_view line = lines_[next_++];
    PaneLayout layout;
    if (line == ".tabs") {
      while (next_ < lines_.size() && !lines_[next_].starts_with('.')) {
        AddLine(layout, lines_[next_++]);
      }
      return layout;
    }
    const auto space = line.find(' ');
    if (space == std::string_view::npos) return std::nullopt;
    if (line.substr(0, space) == ".columns") {
      layout.kind = PaneLayout::Kind::kColumns;
    } else if (line.substr(0, space) == ".rows") {
      layout.kind = PaneLayout::Kind::kRows;
    } else {
      return std::nullopt;
    }
    const char* end = line.data() + line.size();
    const auto [rest, error] =
        std::from_chars(line.data() + space + 1, end, layout.share);
    if (error != std::errc() || rest != end) return std::nullopt;
    layout.share = std::clamp(layout.share, 50, 950);
    for (int i = 0; i < 2; ++i) {
      auto part = Part(depth + 1);
      if (!part) return std::nullopt;
      layout.parts.push_back(std::move(*part));
    }
    return layout;
  }

  const std::vector<std::string>& lines_;
  std::size_t next_ = 0;
};

void AppendNotes(const PaneLayout& pane, std::string& text) {
  for (const auto& id : pane.notes) text += id + "\n";
  if (!pane.shown.empty()) text += pane.shown + "\n";
}

void Append(const PaneLayout& layout, std::string& text) {
  if (layout.kind == PaneLayout::Kind::kTabs) {
    text += ".tabs\n";
    AppendNotes(layout, text);
    return;
  }
  text += layout.kind == PaneLayout::Kind::kColumns ? ".columns " : ".rows ";
  text += std::to_string(layout.share) + "\n";
  for (const auto& part : layout.parts) Append(part, text);
}

}  // namespace

DropZone ZoneAt(int x, int y, int width, int height) {
  if (width <= 0 || height <= 0) return DropZone::kCenter;
  const double across = static_cast<double>(x) / width;
  const double down = static_cast<double>(y) / height;
  double nearest = 0.3;
  DropZone zone = DropZone::kCenter;
  const auto consider = [&](double distance, DropZone candidate) {
    if (distance >= nearest) return;
    nearest = distance;
    zone = candidate;
  };
  consider(across, DropZone::kLeft);
  consider(1 - across, DropZone::kRight);
  consider(down, DropZone::kTop);
  consider(1 - down, DropZone::kBottom);
  return zone;
}

std::vector<std::string> OpenNotes(const PaneLayout& layout) {
  auto notes = layout.notes;
  for (const auto& part : layout.parts) {
    const auto more = OpenNotes(part);
    notes.insert(notes.end(), more.begin(), more.end());
  }
  return notes;
}

Session WithNotes(Session session, const std::vector<std::string>& notes,
                  const std::string& focused) {
  Keep(session.layout, notes);
  auto* pane = PaneWith(session.layout, session.focused);
  if (pane == nullptr) pane = &FirstPane(session.layout);
  for (const auto& id : notes) {
    if (!HasNote(session.layout, id)) pane->notes.push_back(id);
  }
  if (auto* shows = PaneWith(session.layout, focused)) shows->shown = focused;
  if (!Contains(pane->notes, pane->shown) && !pane->notes.empty()) {
    pane->shown = pane->notes.back();
  }
  session.focused = focused;
  return session;
}

Session LoadSession(const std::filesystem::path& root) {
  const auto lines = ReadLines(SessionFile(root));
  if (auto session = Parser(lines).Parse()) return *session;
  // One pane, or a damaged file.
  Session session;
  for (const auto& line : lines) {
    if (!line.empty() && line.front() != '.') AddLine(session.layout, line);
  }
  session.focused = session.layout.shown;
  return session;
}

void SaveSession(const std::filesystem::path& root, const Session& session) {
  std::string text;
  if (session.layout.kind == PaneLayout::Kind::kTabs) {
    AppendNotes(session.layout, text);
  } else {
    Append(session.layout, text);
    if (!session.focused.empty()) text += ".focused " + session.focused + "\n";
  }
  WriteFileAtomically(SessionFile(root), text);
}

}  // namespace mandua
