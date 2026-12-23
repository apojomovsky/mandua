#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace mandua {

/** @brief Everything the user can ask for by name, in any interface. */
enum class CommandId : std::uint8_t {
  kNewNote,
  kNewFolder,
  kSave,
  kRename,
  kDuplicate,
  kContainingFolder,
  kTrash,
  kSync,
  kSetUpSync,
  kCloseTab,
  kCloseOthers,
  kCloseRight,
  kCloseAll,
  kReopen,
  kQuit,
  kUndo,
  kRedo,
  kCut,
  kCopy,
  kPaste,
  kInsertFile,
  kSelectAll,
  kFind,
  kSearch,
  kCopyPath,
  kText,
  kTitle,
  kSubtitle,
  kSection,
  kBold,
  kItalic,
  kCode,
  kLink,
  kBullets,
  kNumbers,
  kTasks,
  kQuote,
  kToggleTask,
  kPalette,
  kPreview,
  kSidePreview,
  kToggleSidebar,
  kFocusSidebar,
  kBacklinks,
  kSplitRight,
  kSplitDown,
  kZoomIn,
  kZoomOut,
  kZoomReset,
  kLivePreview,
  kFormatBar,
  kVim,
  kMouse,
  kTheme,
  kSettings,
  kQuickOpen,
  kFollowLink,
  kNextTab,
  kPreviousTab,
  kReveal,
  kAbout,
};

/** @brief A command, and why an interface may do without it. */
struct CommandInfo {
  /** @brief Which one. */
  CommandId id;
  /** @brief Name shown in menus and palettes. */
  std::string_view title;
  /** @brief Why the terminal app lacks it; empty if it must have it. */
  std::string_view not_in_terminal = {};
  /** @brief Why the desktop app lacks it; empty if it must have it. */
  std::string_view not_on_desktop = {};
};

/** @brief Reason of commands that wait for tabs in the terminal app. */
inline constexpr std::string_view kNoTabsYet =
    "The terminal app shows one note at a time so far";
/** @brief Reason of commands about the size of text. */
inline constexpr std::string_view kTerminalZooms =
    "The terminal sets the size of its text";

/** @brief Every command, in the order of CommandId. */
inline constexpr CommandInfo kCommands[] = {
    {CommandId::kNewNote, "New Note"},
    {CommandId::kNewFolder, "New Folder"},
    {CommandId::kSave, "Save"},
    {CommandId::kRename, "Rename Note"},
    {CommandId::kDuplicate, "Duplicate Note"},
    {CommandId::kContainingFolder, "Open Containing Folder",
     "A terminal may have no file manager to open"},
    {CommandId::kTrash, "Move to Trash"},
    {CommandId::kSync, "Sync Now"},
    {CommandId::kSetUpSync, "Set Up Sync...",
     "The sync command asks for the address and passphrase"},
    {CommandId::kCloseTab, "Close Tab", kNoTabsYet},
    {CommandId::kCloseOthers, "Close Other Tabs", kNoTabsYet},
    {CommandId::kCloseRight, "Close Tabs to the Right", kNoTabsYet},
    {CommandId::kCloseAll, "Close All Tabs", kNoTabsYet},
    {CommandId::kReopen, "Reopen Closed Tab", kNoTabsYet},
    {CommandId::kQuit, "Quit"},
    {CommandId::kUndo, "Undo"},
    {CommandId::kRedo, "Redo"},
    {CommandId::kCut, "Cut"},
    {CommandId::kCopy, "Copy"},
    {CommandId::kPaste, "Paste"},
    {CommandId::kInsertFile, "Insert File...",
     "The terminal app has no way to pick files so far"},
    {CommandId::kSelectAll, "Select All"},
    {CommandId::kFind, "Find in Note"},
    {CommandId::kSearch, "Search All Notes"},
    {CommandId::kCopyPath, "Copy Note Path"},
    {CommandId::kText, "Text"},
    {CommandId::kTitle, "Title"},
    {CommandId::kSubtitle, "Subtitle"},
    {CommandId::kSection, "Section"},
    {CommandId::kBold, "Bold"},
    {CommandId::kItalic, "Italic"},
    {CommandId::kCode, "Code"},
    {CommandId::kLink, "Link"},
    {CommandId::kBullets, "Bulleted List"},
    {CommandId::kNumbers, "Numbered List"},
    {CommandId::kTasks, "Checklist"},
    {CommandId::kQuote, "Quote"},
    {CommandId::kToggleTask, "Tick or Untick Task", "",
     "Checkboxes are clicked on the desktop"},
    {CommandId::kPalette, "Command Palette"},
    {CommandId::kPreview, "Toggle Preview"},
    {CommandId::kSidePreview, "Preview to the Side", kNoTabsYet},
    {CommandId::kToggleSidebar, "Toggle Sidebar",
     "The list of the terminal app cannot be hidden so far"},
    {CommandId::kFocusSidebar, "Focus Sidebar"},
    {CommandId::kBacklinks, "Toggle Backlinks"},
    {CommandId::kSplitRight, "Split Right", kNoTabsYet},
    {CommandId::kSplitDown, "Split Down", kNoTabsYet},
    {CommandId::kZoomIn, "Zoom In", kTerminalZooms},
    {CommandId::kZoomOut, "Zoom Out", kTerminalZooms},
    {CommandId::kZoomReset, "Reset Zoom", kTerminalZooms},
    {CommandId::kLivePreview, "Toggle Live Preview"},
    {CommandId::kFormatBar, "Toggle Formatting Bar",
     "Formats are offered by a key, and take no room otherwise"},
    {CommandId::kVim, "Toggle Vim Mode"},
    {CommandId::kMouse, "Toggle Mouse", "",
     "Only a terminal has another use for the mouse"},
    {CommandId::kTheme, "Toggle Light Theme",
     "The terminal app has one set of colours so far"},
    {CommandId::kSettings, "Settings",
     "The terminal app has no settings screen so far"},
    {CommandId::kQuickOpen, "Quick Open"},
    {CommandId::kFollowLink, "Follow Link"},
    {CommandId::kNextTab, "Next Tab", kNoTabsYet},
    {CommandId::kPreviousTab, "Previous Tab", kNoTabsYet},
    {CommandId::kReveal, "Reveal Note in Sidebar"},
    {CommandId::kAbout, "About Mandu'a"},
};

/** @brief Gets the name of a command.
 * @param id Command.
 * @return Title for menus and palettes.
 */
[[nodiscard]] constexpr std::string_view CommandTitle(CommandId id) {
  return kCommands[static_cast<std::size_t>(id)].title;
}

/** @brief Checks at compile time that an interface has the commands it should.
 * @param has Tells how many times the interface has a command.
 * @param reason Which reason excuses this interface.
 * @return Whether every command is there once, or is excused and absent.
 */
template <typename Count>
[[nodiscard]] constexpr bool HasAllCommands(
    Count has, std::string_view CommandInfo::* reason) {
  std::size_t index = 0;
  for (const CommandInfo& command : kCommands) {
    if (static_cast<std::size_t>(command.id) != index++) return false;
    if (has(command.id) != ((command.*reason).empty() ? 1 : 0)) return false;
  }
  return true;
}

}  // namespace mandua
