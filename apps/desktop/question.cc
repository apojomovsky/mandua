#include "desktop/question.h"

namespace mandua::gui {

bool Confirmed(wxMessageDialog& question, const wxString& yes,
               const wxString& no) {
  question.SetYesNoLabels(yes, no);
  return question.ShowModal() == wxID_YES;
}

}  // namespace mandua::gui
