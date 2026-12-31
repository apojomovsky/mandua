#include "terminal/trash_panel.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

#include "mandua/dates.h"
#include "mandua/language.h"
#include "mandua/trash.h"
#include "mandua/trash_period.h"

#include "terminal/colours.h"

namespace mandua {
namespace {

using ftxui::Event;
using Kind = TrashRow::Kind;

constexpr int kListWidth = 30;

// Its name on one line, with a mark for what is not a note.
std::string Name(const TrashRow& row) {
  return PrintableLine(row.title) + (row.kind == Kind::kFolder ? "/" : "");
}

}  // namespace

TrashPanel::TrashPanel(Workspace& workspace, Diagrams& diagrams)
    : workspace_(workspace), diagrams_(diagrams) {
  Refresh();
}

void TrashPanel::Refresh() {
  rows_ = TrashRows(workspace_.InTrash(), Now(), query_);
  std::set<std::string> there;
  for (const auto& row : All()) there.insert(row.thing.id);
  std::erase_if(picked_, [&there](const std::string& id) {
    return !there.contains(id);
  });
  if (!there.contains(chosen_)) {
    const auto all = All();
    chosen_ = all.empty() ? std::string() : all.front().thing.id;
    scroll_ = 0;
  }
  Read();
}

std::vector<TrashRow> TrashPanel::All() const {
  std::vector<TrashRow> all;
  std::copy_if(rows_.begin(), rows_.end(), std::back_inserter(all),
               [](const TrashRow& row) {
                 return row.kind != Kind::kHeading;
               });
  return all;
}

const TrashRow* TrashPanel::Current() const {
  const auto at =
      std::find_if(rows_.begin(), rows_.end(), [this](const TrashRow& row) {
        return row.kind != Kind::kHeading && row.thing.id == chosen_;
      });
  return at == rows_.end() ? nullptr : &*at;
}

// What the keys act on: what was marked, or what is selected.
std::vector<TrashRow> TrashPanel::Chosen() const {
  auto all = All();
  std::erase_if(all, [this](const TrashRow& row) {
    return picked_.empty() ? row.thing.id != chosen_
                           : !picked_.contains(row.thing.id);
  });
  return all;
}

// What to go on with once some are gone: the next one, or the one before.
std::string TrashPanel::After(const std::vector<TrashRow>& things) const {
  std::string before;
  bool passed = false;
  for (const auto& row : All()) {
    const bool goes = std::any_of(things.begin(), things.end(),
                                  [&row](const TrashRow& thing) {
                                    return thing.thing.id == row.thing.id;
                                  });
    if (goes) {
      passed = true;
    } else if (passed) {
      return row.thing.id;
    } else {
      before = row.thing.id;
    }
  }
  return before;
}

void TrashPanel::Read() {
  const auto* row = Current();
  about_.clear();
  std::string text;
  if (row != nullptr) {
    about_ = AboutTrashed(*row);
    text = ReadTrashed(workspace_.Root(), *row);
  } else if (query_.empty()) {
    text = "# " + Tr("The trash is empty") + "\n\n" +
           Tr("Notes, folders and lists that you delete wait here.");
  } else {
    text = Tr("No matches");
  }
  blocks_ = markdown::Parse(text);
}

void TrashPanel::Select(const std::string& id) {
  if (id == chosen_) return;
  chosen_ = id;
  scroll_ = 0;
  Read();
}

void TrashPanel::Move(int step) {
  const auto all = All();
  if (all.empty()) return;
  const auto at = std::find_if(all.begin(), all.end(),
                               [this](const TrashRow& row) {
                                 return row.thing.id == chosen_;
                               }) -
                  all.begin();
  Select(all[static_cast<std::size_t>(
                 std::clamp<std::ptrdiff_t>(at + step, 0, std::ssize(all) - 1))]
             .thing.id);
}

void TrashPanel::Pick() {
  if (Current() == nullptr) return;
  if (picked_.erase(chosen_) == 0) picked_.insert(chosen_);
}

void TrashPanel::Restore() {
  const auto things = Chosen();
  if (things.empty()) return;
  const auto after = After(things);
  std::size_t count = 0;
  std::string message;
  for (const auto& row : things) {
    const auto restored = workspace_.RestoreTrashed(row.thing.id);
    if (restored) ++count;
    message = AboutRestored(row.thing, restored);
  }
  status_ = count > 1 ? Tr("Restored {0}", ThingCount(count)) : message;
  picked_.clear();
  chosen_ = after;
  scroll_ = 0;
  Refresh();
}

void TrashPanel::Erase(const std::vector<TrashRow>& things) {
  const auto after = After(things);
  std::size_t count = 0;
  for (const auto& row : things) {
    workspace_.EraseTrashed(row.thing.id);
    ++count;
  }
  status_ = Tr("Erased from this computer: {0}", ThingCount(count));
  picked_.clear();
  chosen_ = after;
  scroll_ = 0;
  Refresh();
}

void TrashPanel::Search(const Event& event) {
  if (event == Event::Escape || event == Event::Return) {
    searching_ = false;
    if (event == Event::Escape) query_.clear();
  } else if (event == Event::Backspace) {
    // All bytes of the last character.
    while (!query_.empty() && (query_.back() & 0xC0) == 0x80) query_.pop_back();
    if (!query_.empty()) query_.pop_back();
  } else if (event == Event::ArrowDown || event == Event::ArrowUp) {
    return Move(event == Event::ArrowDown ? 1 : -1);
  } else if (event.is_character()) {
    query_ += event.character();
  }
  Refresh();
}

void TrashPanel::OnEvent(const Event& event) {
  if (searching_) return Search(event);
  if (asking_ != Asking::kNothing) {
    const auto asked = std::exchange(asking_, Asking::kNothing);
    if (event == Event::Character('y') ||
        (Spoken() == Language::kSpanish && event == Event::Character('s'))) {
      if (asked == Asking::kEmpty) {
        // Also what a search leaves out.
        query_.clear();
        Refresh();
        Erase(All());
      } else {
        Erase(Chosen());
      }
    }
    return;
  }
  status_.clear();
  if (event == Event::Escape && !picked_.empty()) {
    picked_.clear();
  } else if (event == Event::Escape && !query_.empty()) {
    query_.clear();
    Refresh();
  } else if (event == Event::Escape || event == Event::Character('q')) {
    closed_ = true;
  } else if (event == Event::ArrowDown || event == Event::Character('j')) {
    Move(1);
  } else if (event == Event::ArrowUp || event == Event::Character('k')) {
    Move(-1);
  } else if (event == Event::PageDown) {
    scroll_ += 10;
  } else if (event == Event::PageUp) {
    scroll_ = std::max(scroll_ - 10, 0);
  } else if (event == Event::Character(' ')) {
    Pick();
    Move(1);
  } else if (event == Event::CtrlA) {
    for (const auto& row : All()) picked_.insert(row.thing.id);
  } else if (event == Event::Character('u')) {
    Restore();
  } else if (event == Event::Character('d') || event == Event::Delete) {
    if (!Chosen().empty()) asking_ = Asking::kErase;
  } else if (event == Event::Character('e')) {
    if (HasTrash(workspace_.Root())) asking_ = Asking::kEmpty;
  } else if (event == Event::Character('/')) {
    searching_ = true;
  }
}

void TrashPanel::Point(const ftxui::Mouse& mouse) {
  using ftxui::Mouse;
  if (asking_ != Asking::kNothing) return;
  if (mouse.button == Mouse::WheelDown || mouse.button == Mouse::WheelUp) {
    const int step = mouse.button == Mouse::WheelDown ? 1 : -1;
    if (list_box_.Contain(mouse.x, mouse.y)) return Move(step);
    scroll_ = std::max(scroll_ + 3 * step, 0);
    return;
  }
  if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
  for (std::size_t i = 0; i < std::min(boxes_.size(), rows_.size()); ++i) {
    if (rows_[i].kind == Kind::kHeading ||
        !boxes_[i].Contain(mouse.x, mouse.y)) {
      continue;
    }
    status_.clear();
    Select(rows_[i].thing.id);
    if (mouse.control) Pick();
    return;
  }
}

ftxui::Element TrashPanel::Draw(int columns) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  Elements lines;
  boxes_.resize(rows_.size());
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    const auto& row = rows_[i];
    if (row.kind == Kind::kHeading) {
      lines.push_back(text(" " + row.title) | color(Colours().muted) |
                      reflect(boxes_[i]));
      continue;
    }
    const bool here = row.thing.id == chosen_;
    auto line = hbox({text(picked_.contains(row.thing.id) ? " ✓ " : "   ") |
                          color(Colours().accent),
                      text(Name(row)) | flex_shrink, filler(),
                      text(" " + row.when + " ") | color(Colours().muted)});
    if (here)
      line = line | bold | bgcolor(Colours().raised) | focus |
             ftxui::focusCursorBlockBlinking;
    lines.push_back(std::move(line) | reflect(boxes_[i]));
  }
  auto list = vbox({vbox(std::move(lines)) | yframe | flex | reflect(list_box_),
                    paragraph(AboutTrashDays(workspace_.TrashDays()) + " " +
                              Tr("This is the trash of this computer only.")) |
                        color(Colours().muted)}) |
              size(WIDTH, EQUAL, kListWidth) | bgcolor(Colours().sidebar);

  std::string about;
  for (const auto& sentence : about_) {
    if (!about.empty()) about += " · ";
    about += PrintableLine(sentence);
  }
  targets_ = {};
  auto content = RenderMarkdown(blocks_, targets_, diagrams_,
                                std::max(columns - kListWidth - 3, 10));
  content->ComputeRequirement();
  scroll_ =
      std::clamp(scroll_, 0,
                 std::max(content->requirement().min_y - 1 -
                              std::max(text_box_.y_max - text_box_.y_min, 0),
                          0));
  // The line that the frame keeps in sight is the last one.
  const int last =
      scroll_ == 0 ? 0
                   : scroll_ + std::max(text_box_.y_max - text_box_.y_min, 0);
  Elements shown;
  if (!about.empty()) {
    shown.push_back(paragraph(about) | color(Colours().muted));
    shown.push_back(text(""));
  }
  shown.push_back(std::move(content) | focusPosition(0, last) | yframe | flex |
                  reflect(text_box_));
  return hbox({std::move(list), separator(),
               hbox({text(" "), vbox(std::move(shown)) | flex}) | flex});
}

ftxui::Element TrashPanel::Prompt() const {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  if (searching_) {
    return hbox({text(" " + Tr("Search:") + " ") | color(Colours().accent),
                 text(query_), text(" ") | focusCursorBarBlinking});
  }
  const auto things = Chosen();
  if (asking_ == Asking::kEmpty) {
    return text(" " + Tr("Erase everything in the trash of this computer?") +
                " " + Tr("(y/N)")) |
           bold;
  }
  if (asking_ == Asking::kErase && !things.empty()) {
    const auto what = things.size() == 1 ? "\"" + Name(things.front()) + "\""
                                         : ThingCount(things.size());
    return text(" " + Tr("Erase {0} from this computer for good?", what) + " " +
                Tr("(y/N)")) |
           bold;
  }
  if (!status_.empty()) return text(" " + PrintableLine(status_));
  if (picked_.size() > 1) {
    return text(" " + Tr("{0} selected", picked_.size())) |
           color(Colours().muted);
  }
  return text("");
}

std::string TrashPanel::Keys() const {
  if (searching_) return Tr("type to filter  ↑↓ select  ⏎ keep  Esc clear");
  if (asking_ != Asking::kNothing)
    return Tr("y confirm  any other key cancels");
  if (rows_.empty()) return Tr("Esc notes");
  return Tr("u restore  Space mark  d erase  e empty  / search  Esc notes");
}

}  // namespace mandua
