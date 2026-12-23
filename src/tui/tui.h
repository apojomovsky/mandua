#pragma once

#include <functional>
#include <string>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>

#include "mandua/workspace.h"

namespace mandua {

/** @brief How the terminal interface talks to background synchronization. */
struct TuiSync {
  /** @brief Short state to show, empty when not set up. */
  std::function<std::string()> status;
  /** @brief Asks for a synchronization. */
  std::function<void()> request;
};

/** @brief Event to deliver when note files changed behind the interface.
 * @return The event.
 */
ftxui::Event NotesChangedEvent();

/** @brief Creates the terminal interface.
 * @param workspace Notes to edit; must outlive the component.
 * @param quit Called once the user quits and no unsaved edit remains.
 * @param sync Synchronization to show and drive; may be empty.
 * @param copy Puts text on the system clipboard; may be empty.
 * @return Root component of the interface.
 */
ftxui::Component MakeTui(Workspace& workspace, std::function<void()> quit,
                         TuiSync sync = {},
                         std::function<void(const std::string&)> copy = {});

}  // namespace mandua
