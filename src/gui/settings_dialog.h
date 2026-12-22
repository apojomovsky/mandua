#pragma once

#include <wx/dialog.h>

#include <functional>

#include "mandua/settings.h"

namespace mandua::gui {

/** @brief Every desktop preference, applied as soon as it changes. */
class SettingsDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Window to centre on.
   * @param settings Preferences to edit; must outlive the dialog.
   * @param apply Called after every change.
   */
  SettingsDialog(wxWindow* parent, Settings& settings,
                 std::function<void()> apply);
};

}  // namespace mandua::gui
