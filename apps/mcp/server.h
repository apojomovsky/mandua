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

/** @brief A note as a PDF file. */
struct Pdf {
  /** @brief The file. */
  std::string bytes;
  /** @brief What is not as expected, a line each; may be empty. */
  std::string problems;
};

/** @brief What an agent may do and is told. */
struct Options {
  /** @brief Whether tools that change notes are left out. */
  bool read_only = false;
  /** @brief Tells why notes may be out of date, or nothing if they are not.
   * Asked at every call, before looking at the notes; may be empty. */
  std::function<std::string()> warning = {};
  /** @brief Tells where the notes are, when the agent connects; may be empty.
   */
  std::function<std::string()> place = {};
  /** @brief Tells what the agent should know once it has changed notes, or
   * nothing. It is told once; may be empty. */
  std::function<std::string()> after_change = {};
  /** @brief Exports a note, given its identifier and what it is for, or
   * nothing; may be empty. Throws if it cannot. */
  std::function<Pdf(const std::string& id, const std::string& profile)> pdf =
      {};
};

/** @brief Model Context Protocol server over one notes directory.
 *
 * Handles one JSON-RPC message at a time, independently of the transport.
 */
class Server {
 public:
  /** @brief Serves a workspace.
   * @param workspace Notes to expose; must outlive the server.
   * @param sync Synchronization to offer agents; may be empty.
   * @param options Limits and warnings.
   */
  explicit Server(Workspace& workspace, SyncNotes sync = {},
                  Options options = {})
      : workspace_(workspace),
        sync_(std::move(sync)),
        options_(std::move(options)) {}

  /** @brief Processes a message.
   * @param message One JSON-RPC message.
   * @return The response line without a newline, or an empty optional for
   * notifications.
   */
  std::optional<std::string> Handle(std::string_view message);

 private:
  Workspace& workspace_;
  SyncNotes sync_;
  Options options_;
  bool initialized_ = false;
};

}  // namespace mandua::mcp
