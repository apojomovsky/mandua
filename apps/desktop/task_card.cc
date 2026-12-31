#include "desktop/task_card.h"

#include <wx/dcbuffer.h>

#include <algorithm>
#include <utility>

#include "mandua/dates.h"

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

using Part = DetailChange::Kind;

constexpr int kMargin = 14;
constexpr int kGap = 8;
constexpr int kTick = 26;
constexpr int kLowestNote = 2;
constexpr int kHighestNote = 10;

// Places controls one after another, and goes to the next line.
class Lines {
 public:
  Lines(const wxWindow* window, int width)
      : left_(Px(window, kMargin)),
        width_(std::max(1, width - 2 * left_)),
        gap_(Px(window, kGap)),
        top_(Px(window, kMargin)) {}

  void Whole(wxWindow* control, int height) {
    control->SetSize(left_, top_, width_, height);
    top_ += height + gap_;
  }

  int left_;
  int width_;
  int gap_;
  int top_;
};

}  // namespace

TaskCard::TaskCard(wxWindow* parent, Handlers handlers)
    : wxPanel(parent),
      handlers_(std::move(handlers)),
      question_(new wxStaticText(this, wxID_ANY, "")),
      mine_(new wxButton(this, wxID_ANY, Tr("Keep Mine"))),
      other_(new wxButton(this, wxID_ANY, Tr("Use the Other"))),
      text_(MakeField(Tr("Text of the task"))),
      note_(MakeField(Tr("Note"),
                      wxTE_MULTILINE | wxTE_NO_VSCROLL | wxBORDER_NONE)),
      note_label_(new wxStaticText(this, wxID_ANY, Tr("Note"))),
      add_(MakeField(Tr("Add a step..."))),
      more_(new wxStaticText(
          this, wxID_ANY,
          Tr("There is more below it. Open its note to see it."))),
      date_(new wxButton(this, wxID_ANY, "")),
      open_note_(new wxButton(this, wxID_ANY, Tr("Open Note"))),
      close_(new wxButton(this, wxID_ANY, Tr("Close"))) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  add_->SetHint(Tr("Add a step..."));
  date_->SetToolTip("Ctrl+E");
  open_note_->SetToolTip("Ctrl+Enter");
  close_->SetToolTip("Esc");
  mine_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Choose(/*mine=*/true);
  });
  other_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Choose(/*mine=*/false);
  });
  date_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (Commit()) handlers_.date();
  });
  open_note_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (Commit()) handlers_.note();
  });
  close_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    handlers_.close();
  });
  for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
    note_->Bind(type, [this](wxFocusEvent& event) {
      event.Skip();
      Refresh();
    });
  }
  note_->Bind(wxEVT_TEXT, [this](wxCommandEvent& event) {
    event.Skip();
    // It grows with what is written.
    CallAfter([this] {
      if (open_) handlers_.resized();
    });
  });
  Bind(wxEVT_CHAR_HOOK, &TaskCard::HandleKey, this);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Hide();
}

wxTextCtrl* TaskCard::MakeField(const wxString& name, long style) {
  auto* field =
      new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                     style == 0 ? wxTE_PROCESS_ENTER : style);
  NameIt(field, name);
  field->SetFont(UiFont(11));
  field->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& event) {
    event.Skip();
    // Writing it replaces what is shown, not while the keyboard moves.
    CallAfter([this] {
      if (open_) Commit();
    });
  });
  if (style != 0) return field;
  field->Bind(wxEVT_TEXT_ENTER, [this, field](wxCommandEvent&) {
    CallAfter([this, field] {
      if (!open_ || !Commit()) return;
      if (field == text_) return handlers_.close();
      // The next step, or one more.
      if (field == add_) return add_->SetFocus();
      Step(1);
    });
  });
  return field;
}

void TaskCard::Open(TaskDetails task, const wxString& date) {
  Forget();
  open_ = true;
  seen_ = std::move(task);
  add_->Clear();
  text_->ChangeValue(Utf(seen_.text));
  note_->ChangeValue(Utf(seen_.note));
  MatchSteps();
  for (std::size_t i = 0; i < steps_.size(); ++i) {
    steps_[i].text->ChangeValue(Utf(seen_.steps[i].text));
  }
  Fill(seen_);
  date_->SetLabel(date.empty() ? Tr("Set Date...") : date);
  Show();
}

void TaskCard::Update(TaskDetails task, const wxString& date) {
  if (!open_) return;
  date_->SetLabel(date.empty() ? Tr("Set Date...") : date);
  // Writing it finds out what changed.
  if (busy_ || conflict_ || Pending()) return;
  const TaskDetails before = std::exchange(seen_, std::move(task));
  Fill(before);
}

void TaskCard::Forget() {
  open_ = false;
  conflict_.reset();
  Hide();
}

void TaskCard::MatchSteps() {
  while (steps_.size() > seen_.steps.size()) {
    const StepRow row = steps_.back();
    steps_.pop_back();
    // It may be in the middle of telling something.
    for (wxWindow* one :
         std::initializer_list<wxWindow*>{row.tick, row.text, row.date}) {
      one->Hide();
      CallAfter([one] {
        one->Destroy();
      });
    }
  }
  while (steps_.size() < seen_.steps.size()) {
    StepRow row{};
    row.tick = new wxCheckBox(this, wxID_ANY, "");
    row.text = MakeField(wxString());
    row.text->SetHint(Tr("Without text it is removed"));
    row.date = new wxStaticText(this, wxID_ANY, "");
    row.date->SetFont(UiFont(10.5));
    row.tick->Bind(wxEVT_CHECKBOX, [this, tick = row.tick](wxCommandEvent&) {
      CallAfter([this, tick] {
        if (!open_) return;
        const bool ready = Commit();
        // Others may have gone meanwhile.
        const auto now = std::find_if(steps_.begin(), steps_.end(),
                                      [tick](const StepRow& one) {
                                        return one.tick == tick;
                                      });
        if (ready && now != steps_.end()) {
          Write({Part::kTick, "",
                 static_cast<std::size_t>(now - steps_.begin())});
        }
        // As it is, if it was not written.
        Fill(seen_);
      });
    });
    steps_.push_back(row);
  }
}

void TaskCard::Fill(const TaskDetails& before) {
  const auto put = [](wxTextCtrl* field, const std::string& old,
                      const std::string& now) {
    const wxString value = Utf(now);
    if (field->GetValue() != Utf(old) || field->GetValue() == value) return;
    const long at = field->GetInsertionPoint();
    field->ChangeValue(value);
    field->SetInsertionPoint(std::min(at, field->GetLastPosition()));
  };
  put(text_, before.text, seen_.text);
  put(note_, before.note, seen_.note);
  MatchSteps();
  for (std::size_t i = 0; i < steps_.size(); ++i) {
    const TaskStep& step = seen_.steps[i];
    const StepRow& row = steps_[i];
    if (i < before.steps.size()) {
      put(row.text, before.steps[i].text, step.text);
    } else {
      row.text->ChangeValue(Utf(step.text));
    }
    row.tick->SetValue(step.done);
    NameIt(row.tick, Utf(step.text));
    NameIt(row.text, Tr("Step {0}", i + 1));
    row.date->SetLabel(step.due ? Utf(DateLabel(*step.due, Now())) : "");
  }
}

std::optional<DetailChange> TaskCard::Pending() const {
  const auto typed = [](const wxTextCtrl* field) {
    return field->GetValue().utf8_string();
  };
  if (typed(text_) != seen_.text)
    return DetailChange{Part::kText, typed(text_)};
  if (typed(note_) != seen_.note)
    return DetailChange{Part::kNote, typed(note_)};
  // From the last one, as those that are removed change the next numbers.
  for (std::size_t i = std::min(steps_.size(), seen_.steps.size()); i-- > 0;) {
    const auto text = typed(steps_[i].text);
    if (text != seen_.steps[i].text) return DetailChange{Part::kStep, text, i};
  }
  if (!add_->IsEmpty()) {
    return DetailChange{Part::kStep, typed(add_), seen_.steps.size()};
  }
  return std::nullopt;
}

bool TaskCard::Commit() {
  if (!open_) return true;
  if (busy_ || conflict_) return false;
  while (const auto change = Pending()) {
    if (!Write(*change)) return false;
  }
  return true;
}

bool TaskCard::Write(const DetailChange& change) {
  busy_ = true;
  auto outcome = handlers_.change(seen_, change);
  busy_ = false;
  if (!outcome) return false;
  if (outcome->kind == DetailOutcome::Kind::kGone) {
    const wxString typed = Utf(change.text);
    Forget();
    handlers_.gone(typed);
    return false;
  }
  if (outcome->kind == DetailOutcome::Kind::kConflict) {
    Ask(*outcome);
    return false;
  }
  const TaskDetails before = std::exchange(seen_, std::move(outcome->task));
  // What was typed there is written, and may be shown another way.
  if (change.kind == Part::kText) {
    text_->ChangeValue(Utf(seen_.text));
  } else if (change.kind == Part::kNote) {
    note_->ChangeValue(Utf(seen_.note));
  } else if (change.kind == Part::kStep) {
    const auto steps = before.steps.size();
    if (change.step >= steps) {
      add_->Clear();
    } else if (seen_.steps.size() < steps) {
      // Those after it take the place of the one before each.
      const auto gone = steps_[change.step];
      steps_.erase(steps_.begin() + static_cast<std::ptrdiff_t>(change.step));
      steps_.push_back(gone);
      TaskDetails moved = before;
      moved.steps.erase(moved.steps.begin() +
                        static_cast<std::ptrdiff_t>(change.step));
      Fill(moved);
      handlers_.resized();
      return true;
    } else {
      steps_[change.step].text->ChangeValue(
          Utf(seen_.steps[std::min(change.step, seen_.steps.size() - 1)].text));
    }
  }
  Fill(before);
  handlers_.resized();
  return true;
}

void TaskCard::Ask(const DetailOutcome& outcome) {
  conflict_ = outcome.change;
  const TaskDetails before = std::exchange(seen_, outcome.task);
  Fill(before);
  question_->SetLabel(
      outcome.other.empty()
          ? Tr("This was removed meanwhile, here or on another device.")
          : Tr("This changed meanwhile, here or on another device. Now it "
               "says: {0}",
               Utf(outcome.other)));
  handlers_.resized();
  mine_->SetFocus();
}

void TaskCard::Choose(bool mine) {
  if (!conflict_) return;
  DetailChange change = *std::exchange(conflict_, std::nullopt);
  const std::size_t step = change.step;
  if (mine) {
    // A step that is gone is written again as a new one.
    change.step = std::min(step, seen_.steps.size());
    if (!Write(change)) return;
  } else if (change.kind == Part::kText) {
    text_->ChangeValue(Utf(seen_.text));
  } else if (change.kind == Part::kNote) {
    note_->ChangeValue(Utf(seen_.note));
  } else if (step < steps_.size()) {
    steps_[step].text->ChangeValue(Utf(seen_.steps[step].text));
  }
  handlers_.resized();
  text_->SetFocus();
}

void TaskCard::Focus() {
  text_->SetFocus();
  text_->SetInsertionPointEnd();
}

void TaskCard::Step(int delta) {
  std::vector<wxWindow*> parts = {mine_, other_, text_, note_};
  for (const auto& step : steps_) {
    parts.push_back(step.tick);
    parts.push_back(step.text);
  }
  parts.insert(parts.end(), {add_, date_, open_note_, close_});
  std::erase_if(parts, [](const wxWindow* one) {
    return !one->IsShown() || !one->IsThisEnabled();
  });
  const auto count = std::ssize(parts);
  const auto now = std::find(parts.begin(), parts.end(), wxWindow::FindFocus());
  const auto at = now == parts.end() ? 0 : now - parts.begin() + delta;
  parts[static_cast<std::size_t>((at + count) % count)]->SetFocus();
}

void TaskCard::HandleKey(wxKeyEvent& event) {
  const int key = event.GetKeyCode();
  const bool control = event.GetModifiers() == wxMOD_CONTROL;
  if (key == WXK_ESCAPE) return handlers_.close();
  if (control && (key == WXK_RETURN || key == WXK_NUMPAD_ENTER)) {
    if (Commit()) handlers_.note();
    return;
  }
  if (key == WXK_TAB && (event.GetModifiers() & ~wxMOD_SHIFT) == 0) {
    // The order of the system would leave for the list behind.
    return Step(event.ShiftDown() ? -1 : 1);
  }
  if (control && key == 'E') {
    if (Commit()) handlers_.date();
    return;
  }
  if (control && key == 'Z') {
    if (conflict_) return;
    // First what was typed and is not written.
    if (Pending()) return Open(TaskDetails(seen_), date_->GetLabel());
    return handlers_.undo();
  }
  event.Skip();
}

void TaskCard::Restyle() {
  for (wxWindow* one : GetChildren()) one->SetFont(UiFont(11));
  const Theme& colours = Colours();
  SetBackgroundColour(colours.raised);
  more_->SetForegroundColour(colours.muted);
  note_label_->SetForegroundColour(colours.muted);
  question_->SetForegroundColour(colours.bright);
  Refresh();
}

int TaskCard::Fit(int width) {
  Lines lines(this, width);
  const int line = text_->GetBestSize().GetHeight();
  const bool asks = conflict_.has_value();
  question_->Show(asks);
  mine_->Show(asks);
  other_->Show(asks);
  if (asks) {
    question_->SetLabel(question_->GetLabel());
    question_->Wrap(lines.width_);
    lines.Whole(question_, question_->GetBestSize().GetHeight());
    int left = lines.left_;
    for (wxButton* button : {mine_, other_}) {
      const int wide = button->GetBestSize().GetWidth();
      button->SetSize(left, lines.top_, wide, line);
      left += wide + lines.gap_;
    }
    lines.top_ += line + lines.gap_;
  }
  // Until somebody chooses, there is nothing else to do.
  for (wxWindow* one : std::initializer_list<wxWindow*>{text_, note_, add_,
                                                        date_, open_note_}) {
    one->Enable(!asks);
  }
  lines.Whole(text_, line);
  const int rows =
      std::clamp(note_->GetNumberOfLines(), kLowestNote, kHighestNote);
  lines.Whole(note_label_, note_label_->GetBestSize().GetHeight());
  lines.top_ -= lines.gap_ / 2;
  note_place_ = {lines.left_, lines.top_, lines.width_,
                 rows * note_->GetCharHeight() + Px(this, 18)};
  // The frame around it is painted here, as round as the others.
  wxRect inside = note_place_;
  inside.Deflate(Px(this, 3), Px(this, 3));
  note_->SetSize(inside);
  lines.top_ += note_place_.height + lines.gap_;
  const int tick = Px(this, kTick);
  for (const auto& step : steps_) {
    step.tick->Enable(!asks);
    step.text->Enable(!asks);
    const int date = step.date->GetLabel().empty()
                         ? 0
                         : step.date->GetBestSize().GetWidth() + lines.gap_;
    step.date->Show(date > 0);
    const int box = step.tick->GetBestSize().GetHeight();
    step.tick->SetSize(lines.left_, lines.top_ + (line - box) / 2, tick, box);
    step.text->SetSize(lines.left_ + tick, lines.top_,
                       std::max(1, lines.width_ - tick - date), line);
    if (date > 0) {
      const int high = step.date->GetBestSize().GetHeight();
      step.date->SetSize(lines.left_ + lines.width_ - date + lines.gap_,
                         lines.top_ + (line - high) / 2, date - lines.gap_,
                         high);
    }
    lines.top_ += line + lines.gap_;
  }
  add_->SetSize(lines.left_ + tick, lines.top_,
                std::max(1, lines.width_ - tick), line);
  lines.top_ += line + lines.gap_;
  more_->Show(seen_.more);
  if (seen_.more) lines.Whole(more_, more_->GetBestSize().GetHeight());
  // The date at the left and the others at the right, or below it.
  const int date = date_->GetBestSize().GetWidth();
  const int note = open_note_->GetBestSize().GetWidth();
  const int close = close_->GetBestSize().GetWidth();
  date_->SetSize(lines.left_, lines.top_, std::min(date, lines.width_), line);
  if (date + note + close + 2 * lines.gap_ > lines.width_) {
    lines.top_ += line + lines.gap_;
  }
  const int right = lines.left_ + lines.width_;
  close_->SetSize(right - close, lines.top_, close, line);
  open_note_->SetSize(right - close - lines.gap_ - note, lines.top_, note,
                      line);
  return lines.top_ + line + Px(this, kMargin);
}

void TaskCard::Paint() {
  wxAutoBufferedPaintDC dc(this);
  UseScaleOf(dc, this);
  const Theme& colours = Colours();
  dc.SetBackground(wxBrush(colours.surface));
  dc.Clear();
  dc.SetBrush(wxBrush(colours.raised));
  dc.SetPen(wxPen(colours.outline));
  dc.DrawRoundedRectangle(GetClientRect(), Px(this, 8));
  dc.SetBrush(wxBrush(colours.surface));
  dc.SetPen(wxPen(note_->HasFocus() ? colours.accent : colours.outline));
  dc.DrawRoundedRectangle(note_place_, Px(this, 8));
}

}  // namespace mandua::gui
