#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <memory>

#include "mandua/table_form.h"

#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief The form that creates and edits a table: a grid, where the current
 * cell is a field. */
class TableDialog : public wxDialog {
 public:
  /** @brief Creates the form.
   * @param parent Window to cover.
   * @param form The table; it has the changes when the form is closed.
   */
  TableDialog(wxWindow* parent, TableForm& form);

  /** @brief Shows the form until it is saved or closed.
   * @return Whether to save the table.
   */
  bool Ask();

 private:
  class Grid;

  // Shows the form after something else than typing changed it.
  void ShowTable(bool from_start = false);
  void ShowSize();
  void Offer(wxButton* button, bool columns);
  void Apply(markdown::Format format);
  bool Letter(int key);
  bool Move(int key, bool control, bool alt);
  void Accept();
  void Leave();
  void HandleKey(wxKeyEvent& event);

  TableForm& form_;
  Grid* grid_;
  wxTextCtrl* field_;
  std::unique_ptr<Glide> glide_;
  wxStaticText* notice_;
  wxStaticText* size_;
  wxButton* row_;
  wxButton* column_;
  wxButton* save_;
  // Whether `Ctrl+T` was the last key.
  bool chord_ = false;
};

}  // namespace mandua::gui
