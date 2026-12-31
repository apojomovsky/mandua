#pragma once

#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/window.h>

#include <functional>

namespace mandua::gui {

/** @brief Says what something is, to who hears the screen.
 * A button or a checkbox with a text of its own does not need it.
 * @param control What the keyboard reaches.
 * @param name Its name, such as that of the label beside it. */
void NameIt(wxWindow* control, const wxString& name);

/** @brief Gives something the name of the label beside it.
 * @param control What the keyboard reaches.
 * @param label Its label, which was made for the same window. */
void NameIt(wxWindow* control, wxStaticText* label);

/** @brief What there is in a list that the app draws by itself. */
struct SpokenRows {
  /** @brief Tells how many rows there are. */
  std::function<int()> count;
  /** @brief Tells which one is selected, from 0; -1 if none is. */
  std::function<int()> selected;
  /** @brief Says all that a row shows, in one line. */
  std::function<wxString(int)> text;
  /** @brief Whether the keyboard moves it from elsewhere, such as the field
   * over it, so that its rows are said although it is not there. */
  bool aloud = false;
};

/** @brief Lets who hears the screen find the rows of a list, after its name.
 * @param list What draws them, which calls `TellRow()`.
 * @param rows What there is in it; used while the list lives. */
void NameRows(wxWindow* list, SpokenRows rows);

/** @brief Tells which row is selected, if it or its text changed.
 * @param list One that went through `NameRows()`. */
void TellRow(wxWindow* list);

}  // namespace mandua::gui
