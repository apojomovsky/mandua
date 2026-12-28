#pragma once

#include <functional>
#include <string>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>

#include "mandua/sync/auto_sync.h"
#include "mandua/sync/status.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief What the terminal interface asks of the program; any may be empty. */
struct TuiHost {
  /** @brief Short synchronization state, empty when not set up. */
  std::function<std::string()> status = {};
  /** @brief Takes what there is to tell about it, once; read upon every
   * NotesChangedEvent() and custom event. */
  std::function<sync::SyncMessage()> news = {};
  /** @brief How the synchronization goes. */
  std::function<sync::AutoStatus()> sync = {};
  /** @brief Draws again; called on another thread. */
  std::function<void()> wake = {};
  /** @brief Asks for a synchronization. */
  std::function<void()> request = {};
  /** @brief Puts text on the system clipboard. */
  std::function<void(const std::string&)> copy = {};
  /** @brief Delivers AutosaveEvent() after a pause this long, in milliseconds,
   * starting over each time. */
  std::function<void(int milliseconds)> schedule = {};
  /** @brief Takes the mouse from the terminal, or gives it back. */
  std::function<void(bool taken)> mouse = {};
  /** @brief Whether it may open on the home, if the user wants that. */
  bool home = false;
  /** @brief Closes these notes and opens those of another folder. */
  std::function<void(const std::filesystem::path&)> open = {};
  /** @brief Turns synchronizing without being asked on or off. */
  std::function<void(bool enabled)> auto_sync = {};
};

/** @brief Event to deliver when note files changed behind the interface.
 * @return The event.
 */
ftxui::Event NotesChangedEvent();

/** @brief Event to deliver once typing has paused.
 * @return The event.
 */
ftxui::Event AutosaveEvent();

/** @brief Creates the terminal interface.
 * @param workspace Notes to edit; must outlive the component.
 * @param quit Called once the user quits and no unsaved edit remains.
 * @param host Callbacks into the program.
 * @return Root component of the interface.
 */
ftxui::Component MakeTui(Workspace& workspace, std::function<void()> quit,
                         TuiHost host = {});

}  // namespace mandua
