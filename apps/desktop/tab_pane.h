#pragma once

#include <wx/aui/auibook.h>

#include <functional>
#include <map>
#include <vector>

#include "mandua/scroll_motion.h"

#include "desktop/frames.h"

namespace mandua::gui {

class Document;

/** @brief One strip of tabs and the note shown below it. */
class TabPane : public wxAuiNotebook {
 public:
  /** @brief Reactions of the area holding the panes; all must be set. */
  struct Handlers {
    /** @brief The pane was clicked or got the focus. */
    std::function<void(TabPane&)> activated;
    /** @brief A tab was clicked. */
    std::function<void(Document&)> clicked;
    /** @brief Another tab became visible. */
    std::function<void()> switched;
    /** @brief The user asked to close a tab. */
    std::function<void(Document&)> close;
    /** @brief A context menu was requested for a tab. */
    std::function<void(Document&)> menu;
    /** @brief A tab is being dragged; receives the pointer on the screen. */
    std::function<void(Document&, const wxPoint&)> drag;
    /** @brief A dragged tab was released there. */
    std::function<void(Document&, const wxPoint&)> drop;
    /** @brief A drag was interrupted. */
    std::function<void()> cancel;
    /** @brief A button asked for another view of the visible note. */
    std::function<void(TabPane&, bool side)> preview;
    /** @brief Tells whether this is the focused pane. */
    std::function<bool(const TabPane&)> focused;
  };

  /** @brief Creates a pane with no tabs.
   * @param parent Owning window.
   * @param handlers Reactions.
   */
  TabPane(wxWindow* parent, Handlers handlers);

  /** @brief Gets the tabs from left to right.
   * @return Notes of the pane.
   */
  [[nodiscard]] std::vector<Document*> All() const;

  /** @brief Gets the visible note.
   * @return Note, or `nullptr` if the pane is empty.
   */
  [[nodiscard]] Document* Shown() const;

  /** @brief Gets the area of the tab strip.
   * @return Rectangle on the screen; empty if there are no tabs.
   */
  [[nodiscard]] wxRect Strip() const;

  /** @brief Finds the tab at a point of the strip.
   * @param point Position on the screen.
   * @return Tab index, or -1 when past the last one.
   */
  [[nodiscard]] int TabAt(const wxPoint& point) const;

  /** @brief Gets the area of a tab.
   * @param index Tab index.
   * @return Rectangle on the screen.
   */
  [[nodiscard]] wxRect TabArea(int index) const;

  /** @brief Moves a tab along the strip, up to its ends.
   * @param document Tab of this pane.
   * @param delta Places to move, to the right if positive.
   */
  void Move(Document& document, int delta);

  /** @brief Lets the tabs glide from where they are to where they will be; to
   * be called before a change. */
  void GlideTabs();

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

  /** @brief Scrolls the tabs so that the shown one is on the screen. */
  void ShowActive();

 private:
  Document* At(int page) const;
  wxAuiTabCtrl* Tabs() const;
  void PlaceButtons(wxAuiTabCtrl& tabs);
  void HandleMotion(wxMouseEvent& event);
  void HandlePress(wxMouseEvent& event);
  void HandleWheel(wxMouseEvent& event);
  void HandleCaptureLost(wxMouseCaptureLostEvent& event);

  int PlaceOf(const wxWindow* page, int x);

  Handlers handlers_;
  // Where tabs were drawn last, and where they glide from.
  std::map<const wxWindow*, int> drawn_;
  std::map<const wxWindow*, int> from_;
  ScrollMotion motion_;
  Frames frames_{this};
};

}  // namespace mandua::gui
