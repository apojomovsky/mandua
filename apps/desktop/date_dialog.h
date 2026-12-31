#pragma once

#include <wx/button.h>
#include <wx/scrolwin.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <memory>
#include <optional>

#include "mandua/date_picker.h"

#include "desktop/note_list.h"
#include "desktop/popup.h"
#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief Asks when a task is due: a field, a list, a calendar, a time and a
 * reminder. */
class DateDialog : public Popup {
 public:
  /** @brief Creates the form near the top of its parent.
   * @param parent Window to cover.
   * @param now The time of the device.
   * @param before When the task is due until now.
   */
  DateDialog(wxWindow* parent, const Moment& now,
             const std::optional<Due>& before);

  /** @brief Shows the form until a date is chosen or it is dismissed.
   * @return The answer, or an empty optional.
   */
  std::optional<DateAnswer> Ask();

 private:
  class Calendar;
  class Chips;

  // As high as its content, or as the screen, where all but the button scrolls.
  void FitScreen();
  void ShowRows();
  void ShowPicked();
  void ShowTime();
  void ShowAdding();
  void AddRemind();
  bool HandleAdding(int key);
  void Go(DatePicker::Part part);
  void Accept();
  void HandleKey(wxKeyEvent& event);

  DatePicker picker_;
  std::optional<DateAnswer> answer_;
  wxScrolledWindow* body_;
  std::unique_ptr<Glide> glide_;
  wxTextCtrl* query_;
  NoteList* list_;
  Calendar* calendar_;
  wxTextCtrl* time_;
  Chips* hours_;
  wxStaticText* remind_label_;
  Chips* remind_;
  // How many of what, for a reminder of any length.
  wxPanel* adding_;
  wxTextCtrl* count_;
  Chips* units_;
  wxStaticText* before_;
  wxButton* add_;
  wxStaticText* summary_;
  wxButton* set_;
};

}  // namespace mandua::gui
