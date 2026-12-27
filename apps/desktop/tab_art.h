#pragma once

#include <wx/aui/auibook.h>

#include <functional>

namespace mandua::gui {

/** @brief What a tab shows besides its title. */
struct TabState {
  /** @brief Whether the tab is a reusable preview, drawn in italics. */
  bool preview = false;
  /** @brief Whether it holds unsaved edits, drawn as a dot. */
  bool dirty = false;
  /** @brief Whether its pane is the one in use of several, marked with
   * the accent. */
  bool focused = true;
};

/** @brief Flat, themed tabs in the style of code editors. */
class TabArt : public wxAuiGenericTabArt {
 public:
  /** @brief Asks for the state of the tab showing a page. */
  using State = std::function<TabState(const wxWindow* page)>;

  /** @brief Creates the art provider.
   * @param state Source of tab states.
   */
  explicit TabArt(State state);

  // Overrides of wxAuiGenericTabArt, documented by wxWidgets.
  /** @cond */
  wxAuiTabArt* Clone() override;
  void DrawBorder(wxDC& dc, wxWindow* window, const wxRect& area) override;
  void DrawBackground(wxDC& dc, wxWindow* window, const wxRect& area) override;
  void DrawTab(wxDC& dc, wxWindow* window, const wxAuiNotebookPage& page,
               const wxRect& area, int close_state, wxRect* tab_area,
               wxRect* close_area, int* extent) override;
  wxSize GetTabSize(wxDC& dc, wxWindow* window, const wxString& caption,
                    const wxBitmapBundle& bitmap, bool active, int close_state,
                    int* extent) override;
  void DrawButton(wxDC& dc, wxWindow* window, const wxRect& area, int button,
                  int state, int orientation, wxRect* button_area) override;
  int GetBorderWidth(wxWindow* window) override;
  int GetIndentSize() override;
  /** @endcond */

 private:
  State state_;
};

}  // namespace mandua::gui
