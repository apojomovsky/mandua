#pragma once

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/stattext.h>

#include <cstddef>
#include <functional>

namespace mandua::gui {

/** @brief Line above a note that has several versions, with what one can do. */
class VersionBar : public wxPanel {
 public:
  /** @brief Creates it hidden.
   * @param parent Page of the note.
   * @param other Shows another version.
   * @param keep Keeps the one of the page.
   */
  VersionBar(wxWindow* parent, std::function<void()> other,
             std::function<void()> keep);

  /** @brief Shows it for a note with versions, and hides it otherwise.
   * @param count How many there are.
   * @return Whether that changed anything.
   */
  bool SetCount(std::size_t count);

  /** @brief Applies the current theme. */
  void Restyle();

 private:
  wxStaticText* text_;
  wxButton* other_;
  wxButton* keep_;
  std::size_t count_ = 0;
};

}  // namespace mandua::gui
