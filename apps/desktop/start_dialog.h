#pragma once

#include <wx/dialog.h>

namespace mandua::gui {

/** @brief What somebody chose to do with their devices. */
enum class DevicesChoice {
  /** @brief Nothing more. */
  kNothing,
  /** @brief Connecting a phone. */
  kPhone,
  /** @brief Connecting another computer. */
  kComputer,
  /** @brief Giving the code that another device shows. */
  kCode,
  /** @brief Connecting a device that is always on. */
  kAlwaysOn,
  /** @brief Updating the one that there is. */
  kUpdate,
  /** @brief This device was disconnected. */
  kLeft,
};

/** @brief Asks what to connect, before this computer shares its notes. */
class StartDialog : public wxDialog {
 public:
  /** @brief Creates the dialog, not shown yet.
   * @param parent Owning window.
   */
  explicit StartDialog(wxWindow* parent);

  /** @brief Asks and waits.
   * @return What was chosen.
   */
  DevicesChoice Ask();

 private:
  DevicesChoice chosen_ = DevicesChoice::kNothing;
};

/** @brief Asks which of two computers has the notes, as the other one is to get
 * them.
 * @param parent Owning window.
 * @return kComputer if it is this one, kCode if it is the other, or kNothing.
 */
[[nodiscard]] DevicesChoice AskWhichHasNotes(wxWindow* parent);

}  // namespace mandua::gui
