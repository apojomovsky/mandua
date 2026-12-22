#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "mandua/sync/sync.h"
#include "mandua/workspace.h"

namespace mandua::mcp {

/** @brief Synchronizes now; empty if the folder was never set up. */
using SyncNotes = std::function<std::optional<sync::Report>()>;

/** @brief Model Context Protocol server over one notes directory.
 *
 * Handles one JSON-RPC message at a time, independently of the transport.
 */
class Server {
 public:
  /** @brief Serves a workspace.
   * @param workspace Notes to expose; must outlive the server.
   * @param sync Synchronization to offer agents; may be empty.
   */
  explicit Server(Workspace& workspace, SyncNotes sync = {})
      : workspace_(workspace), sync_(std::move(sync)) {}

  /** @brief Processes a message.
   * @param message One JSON-RPC message.
   * @return The response line without a newline, or an empty optional for
   * notifications.
   */
  std::optional<std::string> Handle(std::string_view message);

 private:
  Workspace& workspace_;
  SyncNotes sync_;
  bool initialized_ = false;
};

}  // namespace mandua::mcp
