#pragma once

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <functional>
#include <optional>
#include <vector>

#include "mandua/task_details.h"

namespace mandua::gui {

/** @brief A task that is open under its row, to change it there. It writes each
 * part when the keyboard leaves it. */
class TaskCard : public wxPanel {
 public:
  /** @brief Reactions of the window; all must be set. */
  struct Handlers {
    /** @brief Writes a change of the task as it was shown. Nothing is returned
     * if it could not be written, and then it stays typed. */
    std::function<std::optional<DetailOutcome>(const TaskDetails&,
                                               const DetailChange&)>
        change;
    /** @brief The task is not there any more; takes what was typed. */
    std::function<void(const wxString&)> gone;
    /** @brief Its date is to be changed. */
    std::function<void()> date;
    /** @brief Its note is to be opened. */
    std::function<void()> note;
    /** @brief The last change is to be undone. */
    std::function<void()> undo;
    /** @brief The user is done with it. */
    std::function<void()> close;
    /** @brief It needs another height. */
    std::function<void()> resized;
  };

  /** @brief Creates it hidden.
   * @param parent Owning window.
   * @param handlers Reactions.
   */
  TaskCard(wxWindow* parent, Handlers handlers);

  /** @brief Opens a task.
   * @param task The task.
   * @param date When it is due, to show it; may be empty.
   */
  void Open(TaskDetails task, const wxString& date);

  /** @brief Shows the task as it is now, unless something is being typed.
   * @param task The task.
   * @param date When it is due, to show it; may be empty.
   */
  void Update(TaskDetails task, const wxString& date);
  using wxPanel::Update;

  /** @brief Writes what was typed and is not written yet.
   * @return False if something is left to be chosen or could not be written.
   */
  bool Commit();

  /** @brief Hides it, whatever was typed. */
  void Forget();

  /** @brief Tells whether a task is open. */
  [[nodiscard]] bool IsOpen() const { return open_; }

  /** @brief Gets the task as it was last read. */
  [[nodiscard]] const TaskDetails& Seen() const { return seen_; }

  /** @brief Places what is in it.
   * @param width How wide it is.
   * @return How high it has to be.
   */
  int Fit(int width);

  /** @brief Gives the keyboard to its text. */
  void Focus();

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

 private:
  struct StepRow {
    wxCheckBox* tick;
    wxTextCtrl* text;
    wxStaticText* date;
  };

  wxTextCtrl* MakeField(const wxString& name, long style = 0);
  // Has as many rows as steps there are.
  void MatchSteps();
  // Writes in the fields what the task says, but not in those that were
  // changed since `before`.
  void Fill(const TaskDetails& before);
  // The next change that was typed and is not written.
  [[nodiscard]] std::optional<DetailChange> Pending() const;
  bool Write(const DetailChange& change);
  void Ask(const DetailOutcome& outcome);
  void Choose(bool mine);
  // Gives the keyboard to the next part, or to the one before.
  void Step(int delta);
  void HandleKey(wxKeyEvent& event);
  void Paint();

  Handlers handlers_;
  wxStaticText* question_;
  wxButton* mine_;
  wxButton* other_;
  wxTextCtrl* text_;
  wxTextCtrl* note_;
  wxStaticText* note_label_;
  // Where the frame of the note is.
  wxRect note_place_;
  std::vector<StepRow> steps_;
  wxTextCtrl* add_;
  wxStaticText* more_;
  wxButton* date_;
  wxButton* open_note_;
  wxButton* close_;
  TaskDetails seen_;
  // What was typed over something that changed meanwhile.
  std::optional<DetailChange> conflict_;
  bool open_ = false;
  bool busy_ = false;
};

}  // namespace mandua::gui
