#include "terminal/task_panel.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>

#include "mandua/dates.h"
#include "mandua/language.h"

#include "terminal/colours.h"

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Event;
using ftxui::Mouse;

// Marks of control would move the cursor of the terminal.
std::string Safe(std::string text, bool lines) {
  std::replace_if(
      text.begin(), text.end(),
      [lines](char c) {
        return (static_cast<unsigned char>(c) < 0x20U &&
                !(lines && c == '\n')) ||
               c == '\x7f';
      },
      ' ');
  return text;
}

}  // namespace

TaskPanel::TaskPanel(TaskDetails task, Handlers handlers)
    : handlers_(std::move(handlers)),
      form_(std::move(task)),
      // FTXUI shows no cursor in an empty field, so this takes its place.
      empty_(ftxui::Renderer([] {
        auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
        return ftxui::hbox({cursor, ftxui::filler()});
      })) {
  ftxui::InputOption option;
  option.multiline = &multiline_;
  option.cursor_position = &cursor_;
  option.transform = [](ftxui::InputState state) {
    return state.element;
  };
  input_ = ftxui::Input(&text_, option);
  Add(input_);
  Add(empty_);
  GoTo({Part::kText});
}

std::vector<TaskPanel::Spot> TaskPanel::Spots() const {
  if (form_.Question()) return {{Part::kMine}, {Part::kOther}};
  std::vector<Spot> spots = {{Part::kText}, {Part::kNote}};
  for (std::size_t i = 0; i < form_.fields.steps.size(); ++i) {
    spots.push_back({Part::kTick, i});
    spots.push_back({Part::kStep, i});
  }
  for (const Part part : {Part::kAdd, Part::kDate, Part::kOpen, Part::kClose}) {
    spots.push_back({part});
  }
  return spots;
}

std::string* TaskPanel::FieldOf(Spot spot) {
  auto& fields = form_.fields;
  switch (spot.part) {
    case Part::kText:
      return &fields.text;
    case Part::kNote:
      return &fields.note;
    case Part::kAdd:
      return &fields.add;
    case Part::kStep:
      return spot.step < fields.steps.size() ? &fields.steps[spot.step]
                                             : nullptr;
    default:
      return nullptr;
  }
}

ftxui::Component TaskPanel::ActiveChild() {
  if (FieldOf(at_) == nullptr) return nullptr;
  return text_.empty() ? empty_ : input_;
}

void TaskPanel::GoTo(Spot spot) {
  at_ = spot;
  multiline_ = spot.part == Part::kNote;
  const auto* field = FieldOf(spot);
  text_ = field != nullptr ? Safe(*field, multiline_) : "";
  cursor_ = static_cast<int>(text_.size());
}

void TaskPanel::Take() {
  const auto spots = Spots();
  // Its step may be gone.
  if (std::find(spots.begin(), spots.end(), at_) == spots.end()) {
    return GoTo(form_.Question() ? Spot{Part::kMine} : Spot{Part::kAdd});
  }
  const int cursor = cursor_;
  GoTo(at_);
  cursor_ = std::min(cursor, cursor_);
}

void TaskPanel::Update(TaskDetails task, std::string date) {
  date_ = std::move(date);
  // Writing what is typed finds out what changed.
  if (busy_ || form_.Question() || form_.Pending()) return;
  form_.Adopt(std::move(task));
  Take();
}

std::string TaskPanel::Unsaved() const {
  const auto change = form_.Pending();
  return change ? change->text : "";
}

bool TaskPanel::Commit() {
  if (busy_ || form_.Question()) return false;
  while (const auto change = form_.Pending()) {
    if (!Write(*change)) return false;
  }
  return true;
}

bool TaskPanel::Write(const DetailChange& change) {
  busy_ = true;
  const auto outcome = handlers_.change(form_.Seen(), change);
  busy_ = false;
  if (!outcome) return false;
  if (outcome->kind == DetailOutcome::Kind::kGone) {
    handlers_.gone(change.text);
    return false;
  }
  form_.Take(change, *outcome);
  Take();
  return !form_.Question();
}

void TaskPanel::Choose(bool mine) {
  const auto change = form_.Choose(mine);
  if (change && !Write(*change)) return;
  GoTo({Part::kText});
}

void TaskPanel::Tick(std::size_t step) {
  Write({DetailChange::Kind::kTick, "", step});
}

void TaskPanel::Step(int delta) {
  const Spot before = at_;
  if (FieldOf(at_) != nullptr && !Commit()) return;
  const auto spots = Spots();
  // One that was removed leaves its place to the next.
  const bool same = before == at_;
  const auto now = std::find(spots.begin(), spots.end(), before);
  if (now == spots.end()) return GoTo({Part::kAdd});
  const auto count = std::ssize(spots);
  const auto to = (now - spots.begin()) + (same ? delta : 0);
  GoTo(spots[static_cast<std::size_t>((to + count) % count)]);
}

void TaskPanel::Accept() {
  switch (at_.part) {
    case Part::kMine:
      return Choose(/*mine=*/true);
    case Part::kOther:
      return Choose(/*mine=*/false);
    case Part::kText:
      return handlers_.close();
    case Part::kNote:
      return;
    case Part::kTick:
      return Tick(at_.step);
    case Part::kStep:
      return Step(1);
    case Part::kAdd:
      if (Commit()) GoTo({Part::kAdd});
      return;
    case Part::kDate:
      if (Commit()) handlers_.date();
      return;
    case Part::kOpen:
      if (Commit()) handlers_.note();
      return;
    case Part::kClose:
      return handlers_.close();
  }
}

bool TaskPanel::OnEvent(Event event) {
  auto* field = FieldOf(at_);
  const bool asks = form_.Question().has_value();
  if (event == Event::Escape) {
    // Nothing that was typed is lost without asking.
    if (!asks) handlers_.close();
  } else if (event == Event::Tab || event == Event::TabReverse) {
    Step(event == Event::Tab ? 1 : -1);
  } else if (event == Event::CtrlE) {
    if (Commit()) handlers_.date();
  } else if (event == Event::CtrlZ) {
    if (asks) return true;
    // First what was typed and is not written.
    if (form_.Pending()) {
      form_.Reset();
      Take();
    } else {
      handlers_.undo();
    }
  } else if (event == Event::Return && at_.part != Part::kNote) {
    Accept();
  } else if (field == nullptr) {
    if (event == Event::Character(' ')) {
      Accept();
    } else if (event == Event::Character('o') && !asks) {
      if (Commit()) handlers_.note();
    } else if (event == Event::ArrowLeft || event == Event::ArrowUp) {
      Step(-1);
    } else if (event == Event::ArrowRight || event == Event::ArrowDown) {
      Step(1);
    }
  } else if (at_.part != Part::kNote &&
             (event == Event::ArrowUp || event == Event::ArrowDown)) {
    Step(event == Event::ArrowDown ? 1 : -1);
  } else {
    const std::string before = text_;
    const int cursor = cursor_;
    input_->OnEvent(event);
    // What cannot be shown is kept until the field is changed.
    if (text_ != before) {
      *field = text_;
    } else if (cursor_ == cursor && event == Event::ArrowDown) {
      Step(1);
    } else if (cursor_ == cursor && event == Event::ArrowUp) {
      Step(-1);
    }
  }
  return true;
}

void TaskPanel::Paste(const std::string& text) {
  auto* field = FieldOf(at_);
  if (field == nullptr) return;
  const std::string safe = Safe(text, multiline_);
  text_.insert(static_cast<std::size_t>(cursor_), safe);
  cursor_ += static_cast<int>(safe.size());
  *field = text_;
}

void TaskPanel::Point(const Mouse& mouse) {
  if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
  const auto drawn =
      std::find_if(drawn_.begin(), drawn_.end(), [&mouse](const Drawn& one) {
        return one.box.Contain(mouse.x, mouse.y);
      });
  if (drawn == drawn_.end()) return;
  const Spot spot = drawn->spot;
  if (spot == at_ && FieldOf(spot) != nullptr) return;
  const std::size_t steps = form_.fields.steps.size();
  if (!form_.Question() && !Commit()) return;
  // What was under the pointer may have moved.
  if (steps > form_.fields.steps.size()) return;
  GoTo(spot);
  if (FieldOf(spot) == nullptr) Accept();
}

Element TaskPanel::Mark(Spot spot, Element element) {
  drawn_.push_back({spot, {}});
  return std::move(element) | reflect(drawn_.back().box);
}

Element TaskPanel::Button(Spot spot, const std::string& label) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  auto button = text(" " + label + " ") | color(Colours().accent);
  if (spot == at_) {
    button = std::move(button) | bold | Highlighted() | focus |
             focusCursorBlockBlinking;
  }
  return Mark(spot, std::move(button));
}

Element TaskPanel::Field(Spot spot, int width, const std::string& hint) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  Element shown;
  const std::string typed = Safe(*FieldOf(spot), spot.part == Part::kNote);
  if (spot == at_) {
    shown = (text_.empty() ? empty_ : input_)->Render() | Highlighted();
  } else if (typed.empty()) {
    shown = text(hint) | color(Colours().muted);
  } else if (spot.part == Part::kNote) {
    Elements lines;
    for (std::size_t begin = 0; begin <= typed.size();) {
      const auto end = std::min(typed.find('\n', begin), typed.size());
      lines.push_back(paragraph(typed.substr(begin, end - begin)));
      begin = end + 1;
    }
    shown = vbox(std::move(lines));
  } else {
    shown = text(typed);
  }
  return Mark(spot, std::move(shown) | size(WIDTH, EQUAL, width));
}

Element TaskPanel::Draw(int columns) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  drawn_.clear();
  const int width = std::max(columns - 8, 8);
  Elements lines;
  if (const auto question = form_.Question()) {
    lines.push_back(paragraph(Safe(*question, false)) |
                    color(Colours().warning));
    lines.push_back(hbox({Button({Part::kMine}, Tr("Keep Mine")), text("  "),
                          Button({Part::kOther}, Tr("Use the Other"))}));
  }
  lines.push_back(Field({Part::kText}, width, "") | bold);
  lines.push_back(Field({Part::kNote}, width, Tr("Note")));
  const auto& steps = form_.Seen().steps;
  for (std::size_t i = 0; i < steps.size(); ++i) {
    auto tick = text(steps[i].done ? "☑" : "☐") | color(Colours().accent);
    if (at_ == Spot{Part::kTick, i}) {
      tick = std::move(tick) | Highlighted() | focus | focusCursorBlockBlinking;
    }
    const std::string date =
        steps[i].due ? "  " + DateLabel(*steps[i].due, Now()) : "";
    const int room = width - 2 - string_width(date);
    lines.push_back(hbox({Mark({Part::kTick, i}, std::move(tick)), text(" "),
                          Field({Part::kStep, i}, std::max(room, 4),
                                Tr("Without text it is removed")),
                          text(date) | color(Colours().date)}));
  }
  lines.push_back(hbox({text("+ ") | color(Colours().muted),
                        Field({Part::kAdd}, width - 2, Tr("Add a step..."))}));
  if (form_.Seen().more) {
    lines.push_back(
        paragraph(Tr("There is more below it. Open its note to see it.")) |
        color(Colours().muted));
  }
  const std::string date = date_.empty() ? Tr("Set Date...") : date_;
  const std::string note = Tr("Open Note");
  const std::string close = Tr("Close");
  auto when = Button({Part::kDate}, date);
  Element others = hbox(
      {Button({Part::kOpen}, note), text("  "), Button({Part::kClose}, close)});
  const int needed =
      string_width(date) + string_width(note) + string_width(close) + 9;
  if (needed <= width) {
    lines.push_back(hbox({std::move(when), filler(), std::move(others)}));
  } else {
    lines.push_back(std::move(when));
    lines.push_back(std::move(others));
  }
  return hbox({text("   "), vbox(std::move(lines)) | border |
                                color(Colours().text) |
                                size(WIDTH, EQUAL, columns - 4)});
}

std::string TaskPanel::Keys() const {
  if (form_.Question()) return Tr("Tab next  ⏎ choose");
  switch (at_.part) {
    case Part::kText:
      return Tr("Tab next  ⏎ done  Ctrl+E date  Ctrl+Z undo  Esc close");
    case Part::kNote:
      return Tr("Tab next  ⏎ new line  Ctrl+E date  Ctrl+Z undo  Esc close");
    case Part::kStep:
    case Part::kAdd:
      return Tr("Tab next  ⏎ accept  Ctrl+E date  Ctrl+Z undo  Esc close");
    default:
      return Tr("Tab next  ⏎ choose  o open its note  Esc close");
  }
}

}  // namespace mandua
