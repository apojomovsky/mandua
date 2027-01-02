#pragma once

#include <wx/bitmap.h>
#include <wx/dc.h>
#include <wx/window.h>

#include <functional>

#include "desktop/theme.h"

namespace mandua::gui {

/** @brief The drawings of the app, all of one set. */
enum class Icon {
  /** @brief The sidebar. */
  kPanelLeft,
  /** @brief The backlinks. */
  kPanelRight,
  /** @brief A new folder. */
  kFolderPlus,
  /** @brief A new note. */
  kFilePlus,
  /** @brief The formatted text. */
  kBook,
  /** @brief The text and the formatted text beside it. */
  kColumns,
  /** @brief The settings. */
  kSettings,
  /** @brief A date. */
  kCalendar,
  /** @brief Rows and columns. */
  kTable,
  kAttach,
  /** @brief What is due today. */
  kCalendarCheck,
  /** @brief A list. */
  kBullets,
  /** @brief A numbered list. */
  kNumbers,
  /** @brief A checklist. */
  kTasks,
  /** @brief A quote. */
  kQuote,
  /** @brief Code. */
  kCode,
  /** @brief A link. */
  kLink,
  /** @brief Bold text. */
  kBold,
  /** @brief Italic text. */
  kItalic,
  /** @brief What is before, above. */
  kUp,
  /** @brief More below. */
  kDown,
  /** @brief More to the right. */
  kRight,
  /** @brief More to the left. */
  kLeft,
  /** @brief Closing. */
  kClose,
  /** @brief Putting the window away. */
  kMinimize,
  /** @brief The window as large as the screen. */
  kMaximize,
  /** @brief The window as large as before. */
  kRestore,
  /** @brief The home. */
  kHome,
  /** @brief A note. */
  kFile,
  /** @brief A closed folder. */
  kFolder,
  /** @brief An open folder. */
  kFolderOpen,
  /** @brief The trash, with something in it. */
  kTrash,
  /** @brief The trash, with nothing in it. */
  kTrashEmpty,
  /** @brief A picture. */
  kPicture,
  /** @brief The order of a list. */
  kSort,
  /** @brief Tasks that are in no list yet. */
  kInbox,
  /** @brief Making something new. */
  kPlus,
  /** @brief A computer. */
  kComputer,
  /** @brief A phone. */
  kPhone,
  /** @brief A tablet, on its side to tell it from a phone. */
  kTablet,
};

/** @brief Gets an icon, sharp at any zoom.
 * @param window Window it is for, which tells the resolution.
 * @param icon Which one.
 * @param colour Colour of its lines.
 * @param size Side in device-independent pixels at normal zoom.
 * @return Square picture without a background.
 */
[[nodiscard]] wxBitmap IconPicture(const wxWindow* window, Icon icon,
                                   const wxColour& colour, int size = 16);

/** @brief Draws an icon in the middle of an area.
 * @param dc Where to draw.
 * @param window Window it is for, which tells the resolution.
 * @param icon Which one.
 * @param area Where its middle is.
 * @param colour Colour of its lines.
 * @param size Side in device-independent pixels at normal zoom.
 */
void DrawIcon(wxDC& dc, const wxWindow* window, Icon icon, const wxRect& area,
              const wxColour& colour, int size = 16);

/** @brief Flat button with an icon, which leaves the keyboard where it is. */
class IconButton : public wxWindow {
 public:
  /** @brief Creates a button.
   * @param parent Owning window, with the background of the sidebar.
   * @param icon Drawing.
   * @param hint Tooltip.
   * @param action Called on click.
   */
  IconButton(wxWindow* parent, Icon icon, const wxString& hint,
             std::function<void()> action);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

  /** @brief Changes the background, which is that of the sidebar.
   * @param ground Theme colour.
   */
  void SetGround(wxColour Theme::* ground) { ground_ = ground; }

  /** @brief Changes the tooltip.
   * @param hint New one.
   */
  void SetHint(const wxString& hint);

  /** @brief Changes the drawing.
   * @param icon New drawing.
   */
  void SetIcon(Icon icon);

  /** @brief Shows whether what it opens is open.
   * @param on Whether it is.
   */
  void SetOn(bool on);

  /** @brief Keeps the keyboard where it is.
   * @return False.
   */
  [[nodiscard]] bool AcceptsFocus() const override { return false; }

 private:
  void Paint();

  Icon icon_;
  std::function<void()> action_;
  bool hovered_ = false;
  bool on_ = false;
  wxColour Theme::* ground_ = &Theme::sidebar;
};

}  // namespace mandua::gui
