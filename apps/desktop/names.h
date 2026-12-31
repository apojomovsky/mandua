#pragma once

#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/window.h>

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

}  // namespace mandua::gui
