#pragma once

#include <wx/msgdlg.h>

namespace mandua::gui {

/** @brief Asks with buttons that say what they do.
 * @param question Dialog with the styles of a question.
 * @param yes Name of the button that goes on.
 * @param no Name of the button that does not.
 * @return Whether to go on.
 */
bool Confirmed(wxMessageDialog& question, const wxString& yes,
               const wxString& no);

}  // namespace mandua::gui
