#pragma once

#include <wx/panel.h>

#include <functional>
#include <optional>
#include <vector>

#include "desktop/theme.h"

namespace mandua::gui {

/** @brief Flat strip with a text on each side, used for headers and status. */
class Bar : public wxPanel {
 public:
  /** @brief Visual parameters of a bar. */
  struct Style {
    /** @brief Theme colour of the background. */
    wxColour Theme::* background;
    /** @brief Font size of both texts at normal zoom. */
    double points;
    /** @brief Weight of both texts. */
    wxFontWeight weight;
    /** @brief Height in device-independent pixels at normal zoom. */
    int height;
    /** @brief Whether the item is at the left, in a bar with nothing else. */
    bool leading = false;
  };

  /** @brief Clickable dot with a text, before the right text. */
  struct Item {
    /** @brief Colour of the dot. */
    wxColour colour;
    /** @brief Text in the muted colour; may be empty. */
    wxString text;
    /** @brief Tooltip. */
    wxString hint;
    /** @brief Text before that one, left out if there is no room. */
    wxString more = {};
  };

  /** @brief Creates an empty bar.
   * @param parent Owning window.
   * @param style Visual parameters.
   */
  Bar(wxWindow* parent, const Style& style);

  /** @brief Replaces the left text.
   * @param text New text.
   * @param colour Text colour.
   * @param whole Whether other texts give way to it when room is short.
   */
  void SetLeft(const wxString& text, const wxColour& colour,
               bool whole = false);

  /** @brief Puts a word to click after the left text.
   * @param word The word; empty for none.
   */
  void SetLink(const wxString& word);

  /** @brief Sets what clicking that word does.
   * @param action Called on click.
   */
  void OnLinkClick(std::function<void()> action);

  /** @brief Replaces the right text.
   * @param text New text.
   * @param colour Text colour.
   * @param shorter What to show instead if there is no room.
   */
  void SetRight(const wxString& text, const wxColour& colour,
                const wxString& shorter = "");

  /** @brief Shows one of a few words before the right text, in the width of the
   * longest one, so that changing it moves nothing.
   * @param word The word; empty for none.
   * @param colour Its colour.
   * @param words All that it may be.
   */
  void SetState(const wxString& word, const wxColour& colour,
                const std::vector<wxString>& words);

  /** @brief Replaces the item.
   * @param item New item, or an empty optional for none.
   */
  void SetItem(std::optional<Item> item);

  /** @brief Sets what clicking the item does.
   * @param action Called on click.
   */
  void OnItemClick(std::function<void()> action);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

  /** @brief A click does not take the keyboard from elsewhere. @return No. */
  [[nodiscard]] bool AcceptsFocus() const override { return false; }

  /** @brief Tells whether `Tab` stops here. @return If the item does something.
   */
  [[nodiscard]] bool AcceptsFocusFromKeyboard() const override {
    return item_ && item_action_;
  }

 private:
  void Paint();
  /** @brief The texts that fit. */
  struct Room {
    wxString item;
    wxString right;
    // Whether the word of the state is there.
    bool state = false;
    int left = 0;
  };

  Room Arrange() const;
  int StateWidth() const;
  int RightWidth(const Room& room) const;
  int ItemWidth(const wxString& text) const;
  int ItemLeft(const Room& room) const;
  bool OnItem(int x) const;
  bool OnLink(int x) const;
  int LinkWidth() const;
  int LinkLeft(const Room& room) const;
  void Point(int x);

  Style style_;
  wxString left_;
  bool whole_ = false;
  wxString right_;
  wxString shorter_;
  wxColour left_colour_;
  wxColour right_colour_;
  wxString state_;
  wxColour state_colour_;
  std::vector<wxString> states_;
  std::optional<Item> item_;
  std::function<void()> item_action_;
  bool pointed_ = false;
  wxString link_;
  std::function<void()> link_action_;
};

}  // namespace mandua::gui
