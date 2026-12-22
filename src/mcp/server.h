#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "mandua/workspace.h"

namespace mandua::mcp {

/** @brief Model Context Protocol server over one notes directory.
 *
 * Handles one JSON-RPC message at a time, independently of the transport.
 */
class Server {
 public:
  /** @brief Serves a workspace.
   * @param workspace Notes to expose; must outlive the server.
   */
  explicit Server(Workspace& workspace) : workspace_(workspace) {}

  /** @brief Processes a message.
   * @param message One JSON-RPC message.
   * @return The response line without a newline, or an empty optional for
   * notifications.
   */
  std::optional<std::string> Handle(std::string_view message);

 private:
  Workspace& workspace_;
  bool initialized_ = false;
};

}  // namespace mandua::mcp
