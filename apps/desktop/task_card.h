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
#include "mandua/task_form.h"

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

  /** @brief Gets what is typed and not written. @return Empty if nothing. */
  [[nodiscard]] wxString Unsaved();

  /** @brief Tells whether it is writing right now. @return True meanwhile. */
  [[nodiscard]] bool Busy() const { return busy_; }

  /** @brief Hides it, whatever was typed. */
  void Forget();

  /** @brief Tells whether a task is open. */
  [[nodiscard]] bool IsOpen() const { return open_; }

  /** @brief Gets the task as it was last read. */
  [[nodiscard]] const TaskDetails& Seen() const { return form_.Seen(); }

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
  // Takes what is typed, and shows what there is.
  void Read();
  void Fill();
  bool Write(const DetailChange& change);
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
  TaskForm form_;
  bool open_ = false;
  bool busy_ = false;
};

}  // namespace mandua::gui
