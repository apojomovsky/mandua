#pragma once

#include <wx/panel.h>

#include <filesystem>
#include <functional>
#include <string>

#include "mandua/settings.h"

#include "desktop/scroll.h"

class wxButton;      // NOLINT(readability-identifier-naming)
class wxStaticText;  // NOLINT(readability-identifier-naming)

namespace mandua::gui {

class MarkdownView;

/** @brief Shows something that is in the trash, only to read it. */
class TrashPanel : public wxPanel {
 public:
  /** @brief Reactions of the window; all must be set. */
  struct Handlers {
    /** @brief What is shown is wanted back. */
    std::function<void()> restore;
    /** @brief What is shown is to be erased. */
    std::function<void()> erase;
    /** @brief A key was pressed in the text; false if it does nothing. */
    std::function<bool(const wxKeyEvent&)> key;
  };

  /** @brief What it shows. */
  struct Content {
    /** @brief Tells one thing from another. */
    std::string id;
    /** @brief About it, over the text; without it, the buttons are not there.
     */
    wxString about;
    /** @brief Markdown. */
    std::string text;
    /** @brief Folder that pictures are in. */
    std::filesystem::path root;
    /** @brief Note that links to pictures start from. */
    std::string from;
  };

  /** @brief Creates an empty view.
   * @param parent Owning window.
   * @param settings Preferences; must outlive the view.
   * @param handlers Reactions.
   */
  TrashPanel(wxWindow* parent, const Settings& settings, Handlers handlers);

  /** @brief Replaces what is shown.
   * @param content What to show.
   */
  void Show(const Content& content);
  using wxPanel::Show;

  /** @brief Gives the keyboard to the text, to scroll it. */
  void Focus();

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

 private:
  Handlers handlers_;
  wxPanel* head_;
  wxStaticText* about_;
  wxButton* erase_;
  wxButton* restore_;
  wxWindow* line_;
  SmoothView* view_;
  MarkdownView* text_;
};

}  // namespace mandua::gui
