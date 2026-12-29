#pragma once

#include <wx/panel.h>

#include <functional>
#include <vector>

namespace mandua::gui {

/** @brief What is shown in the place of the notes when none is open. */
class EmptyPanel : public wxPanel {
 public:
  /** @brief Something to do, in a line that can be clicked. */
  struct Offer {
    /** @brief What it does. */
    wxString label;
    /** @brief Its shortcut. */
    wxString keys;
    /** @brief Does it. */
    std::function<void()> run;
    /** @brief Whether it can be done now; always, if it is not set. */
    std::function<bool()> possible = {};
  };

  /** @brief Creates it.
   * @param parent Owning window.
   * @param offers What it offers, from top to bottom.
   */
  EmptyPanel(wxWindow* parent, std::vector<Offer> offers);

 private:
  [[nodiscard]] std::vector<const Offer*> Possible() const;
  // Of the title, or of the offer after so many.
  [[nodiscard]] wxRect Place(int offer) const;
  [[nodiscard]] int OfferAt(const wxPoint& point) const;
  void Paint();

  std::vector<Offer> offers_;
  int hover_ = -1;
};

}  // namespace mandua::gui
