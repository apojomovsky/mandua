#pragma once

#include <wx/bmpbndl.h>
#include <wx/panel.h>

#include <functional>
#include <optional>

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
  };

  /** @brief Clickable item drawn before the right text. */
  struct Item {
    /** @brief Drawing in front of the text. */
    enum class Icon { kDot, kNewFolder };

    /** @brief Drawing in front of the text. */
    Icon icon = Icon::kDot;
    /** @brief Colour of the drawing. */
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

  /** @brief Shows a square picture before the left text.
   * @param picture Picture, scaled to fit.
   */
  void SetPicture(const wxBitmapBundle& picture);

  /** @brief Replaces the left text.
   * @param text New text.
   * @param colour Text colour.
   * @param whole Whether other texts give way to it when room is short.
   */
  void SetLeft(const wxString& text, const wxColour& colour,
               bool whole = false);

  /** @brief Replaces the right text.
   * @param text New text.
   * @param colour Text colour.
   * @param shorter What to show instead if there is no room.
   */
  void SetRight(const wxString& text, const wxColour& colour,
                const wxString& shorter = "");

  /** @brief Makes the right text clickable.
   * @param action Called on click.
   * @param hint Tooltip.
   */
  void OnRightClick(std::function<void()> action, const wxString& hint);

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

 private:
  /** @brief Clickable parts. */
  enum class Part { kNone, kItem, kRight };

  void Paint();
  void DrawNewFolder(wxDC& dc, int left, int middle,
                     const wxColour& colour) const;
  /** @brief The texts that fit. */
  struct Room {
    wxString item;
    wxString right;
    int left = 0;
  };

  Room Arrange() const;
  int Start() const;
  int ItemWidth(const wxString& text) const;
  Part PartAt(int x) const;
  void Point(int x);

  Style style_;
  wxBitmapBundle picture_;
  wxString left_;
  bool whole_ = false;
  wxString right_;
  wxString shorter_;
  wxColour left_colour_;
  wxColour right_colour_;
  std::function<void()> action_;
  wxString hint_;
  std::optional<Item> item_;
  std::function<void()> item_action_;
  Part pointed_ = Part::kNone;
};

}  // namespace mandua::gui
