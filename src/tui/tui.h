#pragma once

#include <functional>

#include <ftxui/component/component_base.hpp>

#include "mandua/workspace.h"

namespace mandua {

/** @brief Creates the terminal interface.
 * @param workspace Notes to edit; must outlive the component.
 * @param quit Called once the user quits and no unsaved edit remains.
 * @return Root component of the interface.
 */
ftxui::Component MakeTui(Workspace& workspace, std::function<void()> quit);

}  // namespace mandua
