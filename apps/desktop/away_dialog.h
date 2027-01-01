#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/stattext.h>

#include <filesystem>
#include <string>

#include "mandua/sync/away.h"

namespace mandua::gui {

/** @brief Shows a page that explains something.
 * @param parent Window it is about.
 * @param root Notes directory, for the preferences on how pages look.
 * @param title Title of its window.
 * @param text Markdown.
 */
void ShowPage(wxWindow* parent, const std::filesystem::path& root,
              const wxString& title, const std::string& text);

/** @brief Shows the page that says how synchronizing away from home works.
 * @param parent Window it is about.
 * @param root Notes directory, for the preferences on how pages look.
 */
void ShowAwayPage(wxWindow* parent, const std::filesystem::path& root);

/** @brief Changes whether devices synchronize away from home too. */
class AwayDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Owning window.
   * @param root Notes directory, connected to a server.
   */
  AwayDialog(wxWindow* parent, const std::filesystem::path& root);

 private:
  void Choose(bool relay);
  void UseOwn();
  void Follow();

  const std::filesystem::path root_;
  bool told_ = false;
  wxStaticText* status_;
  wxButton* how_;
  wxButton* home_;
  wxButton* relay_;
  wxButton* own_;
  // Last, so that it stops before what it tells goes away.
  sync::AwayChoice choice_;
};

}  // namespace mandua::gui
