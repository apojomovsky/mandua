#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

#include "mandua/language.h"

namespace mandua {

/** @brief Everything the user can ask for by name, in any interface. */
enum class CommandId : std::uint8_t {
  kNewNote,
  kNewFolder,
  /** @brief Asks for a task, to add it. */
  kNewTask,
  /** @brief Asks for the name of a list of tasks. */
  kNewList,
  kSave,
  kRename,
  /** @brief Asks for the folder where one or several notes go. */
  kMoveToFolder,
  kDuplicate,
  /** @brief Shows the other version of a note that has two. */
  kOtherVersion,
  /** @brief Leaves the note with only the version that is open. */
  kKeepVersion,
  kContainingFolder,
  kExportPdf,
  /** @brief Writes all notes to one file. */
  kSaveCopy,
  /** @brief Adds the notes of such a file. */
  kBringBackCopy,
  kTrash,
  kRestore,
  kCloseTab,
  kCloseOthers,
  kCloseRight,
  kCloseAll,
  kQuit,
  kUndo,
  kRedo,
  kCut,
  kCopy,
  kPaste,
  kInsertFile,
  kSelectAll,
  kFind,
  kReplace,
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
  kIndent,
  kOutdent,
  /** @brief Asks when a task is due. */
  kSetDate,
  /** @brief Asks which list the selected task goes to. */
  kFileTask,
  /** @brief Deletes the selected task. */
  kDeleteTask,
  kQuote,
  /** @brief Opens the form of the table at the cursor, or of a new one. */
  kTable,
  kToggleTask,
  kPalette,
  kPreview,
  kSidePreview,
  /** @brief Shows the diagrams of the note, one at a time. */
  kDiagrams,
  kToggleSidebar,
  kFocusSidebar,
  /** @brief Folds every folder of the list. */
  kCollapseAll,
  /** @brief Asks for the order of the list of notes. */
  kSortNotes,
  kBacklinks,
  kSplitRight,
  kSplitDown,
  kNextPane,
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
  /** @brief Shows a glimpse of tasks and notes. */
  kHome,
  /** @brief Goes back to the notes. */
  kNotes,
  /** @brief Shows the tasks of all notes. */
  kTaskLists,
  /** @brief Shows what was deleted. */
  kTrashView,
  kFollowLink,
  /** @brief Returns to the place that a jump left. */
  kBack,
  /** @brief Goes there again, after going back. */
  kForward,
  kReopen,
  kNextTab,
  kPreviousTab,
  kMoveTabLeft,
  kMoveTabRight,
  kReveal,
  kSync,
  /** @brief Shows who shares the notes. */
  kDevices,
  kAbout,
};

/** @brief The apps that people use, each a bit of a set. */
enum class App : std::uint8_t {
  /** @brief Desktop app. */
  kDesktop = 1,
  /** @brief Terminal app. */
  kTerminal = 2,
  /** @brief Android app. */
  kPhone = 4,
};

/** @brief Puts apps together.
 * @param first An app.
 * @param second Another one.
 * @return Both, as a set of bits.
 */
[[nodiscard]] constexpr unsigned operator|(App first, App second) {
  return static_cast<unsigned>(first) | static_cast<unsigned>(second);
}

/** @brief Apps that do without a command. */
struct Absence {
  /** @brief None. */
  constexpr Absence() = default;
  /** @brief One app.
   * @param app Which one.
   * @param why The reason, which has to be there.
   */
  constexpr Absence(App app, std::string_view why)
      : Absence(static_cast<unsigned>(app), why) {}
  /** @brief Some apps, with the same reason.
   * @param set Which ones.
   * @param why The reason, which has to be there.
   */
  constexpr Absence(unsigned set, std::string_view why)
      : apps(set), reason(why) {}

  /** @brief Bits of the apps. */
  unsigned apps = 0;
  /** @brief Why they lack it. */
  std::string_view reason = {};
};

/** @brief A command, which every app has unless there is a reason. */
struct CommandInfo {
  /** @brief Which one. */
  CommandId id;
  /** @brief Name shown in menus and palettes. */
  std::string_view title;
  /** @brief Who does without it. */
  Absence absence = {};
  /** @brief Name of what it turns on and off, for menus that tick it. */
  const char* ticked = nullptr;

  /** @brief Tells whether an app has it.
   * @param app The app.
   * @return False if it is excused.
   */
  [[nodiscard]] constexpr bool In(App app) const {
    return (absence.apps & static_cast<unsigned>(app)) == 0;
  }
};

/** @brief Why there are no commands about text size. */
inline constexpr Absence kSystemZooms = {
    App::kTerminal | App::kPhone, "The system sets the size of its text"};
/** @brief Why there are no commands about tabs and panes. */
inline constexpr Absence kOneNote = {App::kPhone,
                                     "A phone shows one note at a time"};
/** @brief Why there are no commands to go through the places in notes. */
inline constexpr Absence kLeavesNote = {
    App::kPhone,
    "Its back gesture leads out of a note, and to no earlier one so far"};
/** @brief Why there are no commands about the clipboard. */
inline constexpr Absence kSystemEdits = {
    App::kPhone, "The system offers it beside the selected text"};

/** @brief Every command, in the order of CommandId. */
inline constexpr CommandInfo kCommands[] = {
    {CommandId::kNewNote, "New Note"},
    {CommandId::kNewFolder, "New Folder"},
    {CommandId::kNewTask, "New Task..."},
    {CommandId::kNewList, "New List..."},
    {CommandId::kSave, "Save", {App::kPhone, "Notes are saved by themselves"}},
    {CommandId::kRename, "Rename Note"},
    {CommandId::kMoveToFolder, "Move to Folder..."},
    {CommandId::kDuplicate, "Duplicate Note"},
    {CommandId::kOtherVersion, "See the Other Version"},
    {CommandId::kKeepVersion, "Keep This Version..."},
    {CommandId::kContainingFolder,
     "Open Containing Folder",
     {App::kTerminal | App::kPhone, "There may be no file manager to open"}},
    {CommandId::kExportPdf, "Export to PDF..."},
    {CommandId::kSaveCopy, "Save a Copy..."},
    {CommandId::kBringBackCopy, "Bring Back a Copy..."},
    {CommandId::kTrash, "Move to Trash"},
    {CommandId::kRestore,
     "Restore Last Trashed",
     {App::kPhone, "The message has Undo, and the trash the rest"}},
    {CommandId::kCloseTab, "Close Tab", kOneNote},
    {CommandId::kCloseOthers, "Close Other Tabs", kOneNote},
    {CommandId::kCloseRight, "Close Tabs to the Right", kOneNote},
    {CommandId::kCloseAll, "Close All Tabs", kOneNote},
    {CommandId::kQuit, "Quit", {App::kPhone, "The system closes apps"}},
    {CommandId::kUndo, "Undo"},
    {CommandId::kRedo, "Redo"},
    {CommandId::kCut, "Cut", kSystemEdits},
    {CommandId::kCopy, "Copy", kSystemEdits},
    {CommandId::kPaste, "Paste", kSystemEdits},
    {CommandId::kInsertFile, "Insert File..."},
    {CommandId::kSelectAll, "Select All", kSystemEdits},
    {CommandId::kFind, "Find in Note"},
    {CommandId::kReplace, "Replace in Note..."},
    {CommandId::kSearch, "Search All Notes"},
    {CommandId::kCopyPath,
     "Copy Note Path",
     {App::kPhone, "Other apps cannot open the files of this one"}},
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
    {CommandId::kIndent, "Indent"},
    {CommandId::kOutdent, "Outdent"},
    {CommandId::kSetDate, "Set Date..."},
    {CommandId::kFileTask, "Move Task to List..."},
    {CommandId::kDeleteTask, "Delete Task"},
    {CommandId::kQuote, "Quote"},
    {CommandId::kTable, "Table..."},
    {CommandId::kToggleTask,
     "Tick or Untick Task",
     {App::kPhone, "Checkboxes are tapped there"}},
    {CommandId::kPalette,
     "Command Palette",
     {App::kPhone, "Its menus have them all"}},
    {CommandId::kPreview, "Toggle Preview", {}, Mark("Preview")},
    {CommandId::kSidePreview, "Preview to the Side", kOneNote,
     Mark("Preview to the Side")},
    {CommandId::kDiagrams, "Show Diagrams"},
    {CommandId::kToggleSidebar, "Toggle Sidebar", {}, Mark("Sidebar")},
    {CommandId::kFocusSidebar,
     "Focus Sidebar",
     {App::kPhone, "The list of notes is a screen of its own"}},
    {CommandId::kCollapseAll, "Collapse All Folders"},
    {CommandId::kSortNotes, "Sort Notes..."},
    {CommandId::kBacklinks, "Toggle Backlinks", {}, Mark("Backlinks")},
    {CommandId::kSplitRight, "Split Right", kOneNote},
    {CommandId::kSplitDown, "Split Down", kOneNote},
    {CommandId::kNextPane, "Focus Next Pane", kOneNote},
    {CommandId::kZoomIn, "Zoom In", kSystemZooms},
    {CommandId::kZoomOut, "Zoom Out", kSystemZooms},
    {CommandId::kZoomReset, "Reset Zoom", kSystemZooms},
    {CommandId::kLivePreview, "Toggle Live Preview", {}, Mark("Live Preview")},
    {CommandId::kFormatBar,
     "Toggle Formatting Bar",
     {App::kTerminal,
      "Formats are offered by a key, and take no room otherwise"},
     Mark("Formatting Bar")},
    {CommandId::kVim,
     "Toggle Vim Mode",
     {App::kPhone, "Its keys are for a real keyboard"},
     Mark("Vim Mode")},
    {CommandId::kMouse,
     "Toggle Mouse",
     {App::kDesktop | App::kPhone,
      "Only a terminal has another use for the mouse"},
     Mark("Mouse")},
    {CommandId::kTheme, "Toggle Light Theme", {}, Mark("Light Theme")},
    {CommandId::kSettings, "Settings"},
    {CommandId::kQuickOpen, "Quick Open"},
    {CommandId::kHome, "Home"},
    {CommandId::kNotes, "Notes"},
    {CommandId::kTaskLists, "Tasks"},
    {CommandId::kTrashView, "Trash"},
    {CommandId::kFollowLink, "Follow Link"},
    {CommandId::kBack, "Back", kLeavesNote},
    {CommandId::kForward, "Forward", kLeavesNote},
    {CommandId::kReopen, "Reopen Closed Tab", kOneNote},
    {CommandId::kNextTab, "Next Tab", kOneNote},
    {CommandId::kPreviousTab, "Previous Tab", kOneNote},
    {CommandId::kMoveTabLeft, "Move Tab Left", kOneNote},
    {CommandId::kMoveTabRight, "Move Tab Right", kOneNote},
    {CommandId::kReveal, "Reveal Note in Sidebar"},
    {CommandId::kSync, "Sync Now"},
    {CommandId::kDevices, "Devices..."},
    {CommandId::kAbout, "About Mandu'a"},
};

/** @brief Where a menu, or a part of one after a line, begins. */
struct MenuPart {
  /** @brief Name of the menu, with `&` before the letter that opens it. */
  const char* menu;
  /** @brief First command; the part goes on until the next one. */
  CommandId first;
};

/** @brief The menus of the apps for computers. */
inline constexpr MenuPart kMenuParts[] = {
    {Mark("&File"), CommandId::kNewNote},
    {Mark("&File"), CommandId::kCloseTab},
    {Mark("&File"), CommandId::kQuit},
    {Mark("&Edit"), CommandId::kUndo},
    {Mark("&Edit"), CommandId::kCut},
    {Mark("&Edit"), CommandId::kFind},
    {Mark("F&ormat"), CommandId::kText},
    {Mark("F&ormat"), CommandId::kBold},
    {Mark("F&ormat"), CommandId::kBullets},
    {Mark("&View"), CommandId::kPalette},
    {Mark("&View"), CommandId::kPreview},
    {Mark("&View"), CommandId::kToggleSidebar},
    {Mark("&View"), CommandId::kZoomIn},
    {Mark("&View"), CommandId::kLivePreview},
    {Mark("&Go"), CommandId::kQuickOpen},
    {Mark("&Devices"), CommandId::kSync},
    {Mark("&Help"), CommandId::kAbout},
};

/** @brief Goes over the menus of an app, in order.
 * @param app The app.
 * @param begin Called with the name of each menu.
 * @param add Called with each command, and with null for a line between two.
 */
template <typename Begin, typename Add>
void ForEachMenu(App app, Begin begin, Add add) {
  std::string_view menu;
  bool line = false;
  auto part = std::begin(kMenuParts);
  for (const CommandInfo& command : kCommands) {
    if (part != std::end(kMenuParts) && part->first == command.id) {
      line = menu == part->menu;
      if (!line) begin(part->menu);
      menu = part->menu;
      ++part;
    }
    if (!command.In(app)) continue;
    if (line) add(static_cast<const CommandInfo*>(nullptr));
    line = false;
    add(&command);
  }
}

/** @brief Gets the name of a command.
 * @param id Command.
 * @return Title for menus and palettes.
 */
[[nodiscard]] constexpr std::string_view CommandTitle(CommandId id) {
  return kCommands[static_cast<std::size_t>(id)].title;
}

/** @brief The keys of a command. */
struct CommandKey {
  /** @brief Which one. */
  CommandId id;
  /** @brief Its keys, with a blank between those pressed in turn. */
  const char* keys;
};

/** @brief The keys of the desktop and of a phone with a keyboard.
 *
 * Those of the terminal are its own, as it cannot tell some of these.
 */
inline constexpr CommandKey kCommandKeys[] = {
    {CommandId::kNewNote, "Ctrl+N"},
    {CommandId::kNewTask, "Alt+N"},
    {CommandId::kSave, "Ctrl+S"},
    {CommandId::kRename, "F2"},
    {CommandId::kContainingFolder, "Shift+Alt+R"},
    {CommandId::kTrash, "Ctrl+Shift+D"},
    {CommandId::kCloseTab, "Ctrl+W"},
    {CommandId::kCloseAll, "Ctrl+K Ctrl+W"},
    {CommandId::kReopen, "Ctrl+Shift+T"},
    {CommandId::kQuit, "Ctrl+Q"},
    {CommandId::kUndo, "Ctrl+Z"},
    {CommandId::kRedo, "Ctrl+Y"},
    {CommandId::kCut, "Ctrl+X"},
    {CommandId::kCopy, "Ctrl+C"},
    {CommandId::kPaste, "Ctrl+V"},
    {CommandId::kSelectAll, "Ctrl+A"},
    {CommandId::kFind, "Ctrl+F"},
    {CommandId::kReplace, "Ctrl+H"},
    {CommandId::kSearch, "Ctrl+Shift+F"},
    {CommandId::kText, "Ctrl+T 0"},
    {CommandId::kTitle, "Ctrl+T 1"},
    {CommandId::kSubtitle, "Ctrl+T 2"},
    {CommandId::kSection, "Ctrl+T 3"},
    {CommandId::kBold, "Ctrl+T B"},
    {CommandId::kItalic, "Ctrl+T I"},
    {CommandId::kCode, "Ctrl+T K"},
    {CommandId::kLink, "Ctrl+T W"},
    {CommandId::kBullets, "Ctrl+T L"},
    {CommandId::kNumbers, "Ctrl+T N"},
    {CommandId::kTasks, "Ctrl+T C"},
    {CommandId::kIndent, "Tab"},
    {CommandId::kOutdent, "Shift+Tab"},
    {CommandId::kSetDate, "Ctrl+E"},
    {CommandId::kQuote, "Ctrl+T Q"},
    {CommandId::kTable, "Ctrl+T T"},
    {CommandId::kToggleTask, "Ctrl+T X"},
    {CommandId::kPalette, "Ctrl+Shift+P"},
    {CommandId::kPreview, "Alt+P"},
    {CommandId::kSidePreview, "Alt+V"},
    {CommandId::kToggleSidebar, "Ctrl+B"},
    {CommandId::kFocusSidebar, "Ctrl+Shift+E"},
    {CommandId::kBacklinks, "Ctrl+Shift+B"},
    {CommandId::kSplitRight, "Ctrl+\\"},
    {CommandId::kNextPane, "F6"},
    {CommandId::kZoomIn, "Ctrl+="},
    {CommandId::kZoomOut, "Ctrl+-"},
    {CommandId::kZoomReset, "Ctrl+0"},
    {CommandId::kSettings, "Ctrl+,"},
    {CommandId::kQuickOpen, "Ctrl+P"},
    {CommandId::kHome, "Alt+Home"},
    {CommandId::kTaskLists, "Ctrl+G"},
    {CommandId::kTrashView, "Alt+Delete"},
    {CommandId::kFollowLink, "F12"},
    {CommandId::kBack, "Alt+Left"},
    {CommandId::kForward, "Alt+Right"},
    {CommandId::kNextTab, "Ctrl+PgDn"},
    {CommandId::kPreviousTab, "Ctrl+PgUp"},
    {CommandId::kMoveTabLeft, "Ctrl+Shift+PgUp"},
    {CommandId::kMoveTabRight, "Ctrl+Shift+PgDn"},
};

/** @brief Gets the keys of a command, as they are shown.
 * @param id Command.
 * @return Such as `Ctrl+Shift+F`, or empty if it has none.
 */
[[nodiscard]] constexpr const char* CommandKeys(CommandId id) {
  for (const auto& [command, keys] : kCommandKeys) {
    if (command == id) return keys;
  }
  return "";
}

/** @brief The word for a command among those that `Ctrl+T` offers. */
struct FormatWord {
  /** @brief The command. */
  CommandId id;
  /** @brief The word, to be translated. */
  const char* word;
};

/** @brief What `Ctrl+T` offers, in short, as all of it goes in a row. */
inline constexpr FormatWord kFormatWords[] = {
    {CommandId::kText, Mark("text")},
    {CommandId::kTitle, Mark("title")},
    {CommandId::kSubtitle, Mark("subtitle")},
    {CommandId::kSection, Mark("section")},
    {CommandId::kBold, Mark("bold")},
    {CommandId::kItalic, Mark("italic")},
    {CommandId::kBullets, Mark("list")},
    {CommandId::kNumbers, Mark("numbers")},
    {CommandId::kTasks, Mark("checklist")},
    {CommandId::kQuote, Mark("quote")},
    {CommandId::kCode, Mark("code")},
    {CommandId::kLink, Mark("link")},
    {CommandId::kToggleTask, Mark("tick")},
    {CommandId::kTable, Mark("table")},
};

/** @brief Gets the word for a command that `Ctrl+T` offers.
 * @param id Command.
 * @return The word, to be translated, or empty if it is not offered.
 */
[[nodiscard]] constexpr const char* WordOf(CommandId id) {
  for (const auto& [command, word] : kFormatWords) {
    if (command == id) return word;
  }
  return "";
}

/** @brief Checks at compile time that an app has the commands it should.
 * @param has Tells how many times the app has a command.
 * @param app The app.
 * @return Whether every command is there once, or is excused and absent.
 */
template <typename Count>
[[nodiscard]] constexpr bool HasAllCommands(Count has, App app) {
  std::size_t index = 0;
  for (const CommandInfo& command : kCommands) {
    if (static_cast<std::size_t>(command.id) != index++) return false;
    if (command.absence.apps != 0 && command.absence.reason.empty()) {
      return false;
    }
    if (has(command.id) != (command.In(app) ? 1 : 0)) return false;
  }
  return true;
}

}  // namespace mandua
