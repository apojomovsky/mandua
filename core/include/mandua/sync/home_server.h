#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "mandua/sync/connection.h"

namespace mandua::sync {

/** @brief Gets the address of this computer in its local network, without
 * sending anything.
 * @return IPv4 address; empty if it is in none.
 */
[[nodiscard]] std::string AddressHere();

/** @brief Tells whether an address is one of this computer, in any network.
 * @param address IPv4 address in numbers.
 * @return Whether it leads back here.
 */
[[nodiscard]] bool IsThisDevice(const std::string& address);

/** @brief Tells how others reach the server of a folder.
 * @param root Notes directory.
 * @param access How this computer does.
 * @return The same, unless this computer serves the folder itself: then, with
 * its address in the local network.
 * @throws std::runtime_error if it does, and is not in a local network.
 */
[[nodiscard]] ServerAccess AsOthersReach(const std::filesystem::path& root,
                                         ServerAccess access);

/** @brief Tells whether a folder is shared by this computer itself, so that the
 * others get changes only while it is on.
 * @param root Notes directory.
 * @return Whether there is no always-on device.
 */
[[nodiscard]] bool SharesItself(const std::filesystem::path& root);

/** @brief The server of a computer that serves its own notes to other devices,
 * without an always-on device. One program runs it at a time. */
class HomeServer {
 public:
  /** @brief Starts to serve a folder for the first time. What an earlier try
   * left is used again.
   * @param root Notes directory.
   * @param anew Whether to leave alone what there is from before, and begin
   * with another that is empty.
   * @return Server, running.
   * @throws std::runtime_error if it cannot listen or keep its data.
   */
  [[nodiscard]] static std::unique_ptr<HomeServer> Create(
      const std::filesystem::path& root, bool anew = false);

  /** @brief Serves a folder again.
   * @param root Notes directory.
   * @return Nothing if this computer does not serve it, or another program
   * does it already.
   * @throws std::runtime_error if it cannot listen or read its data.
   */
  [[nodiscard]] static std::unique_ptr<HomeServer> Resume(
      const std::filesystem::path& root);

  /** @brief Tells whether it is the one that somebody uses.
   * @param access How they reach theirs, from this computer.
   * @return Whether it is this one.
   */
  [[nodiscard]] bool Serves(const ServerAccess& access) const;

  /** @brief Stops. */
  ~HomeServer();

  HomeServer(const HomeServer&) = delete;
  HomeServer& operator=(const HomeServer&) = delete;

  /** @brief Lets one more device join, as the first one: this computer.
   * @return Access with an invitation, for Joiner.
   */
  [[nodiscard]] ServerAccess Invite();

 private:
  struct Impl;
  explicit HomeServer(std::unique_ptr<Impl> impl);
  static std::unique_ptr<HomeServer> Start(const std::filesystem::path& root,
                                           const std::string& name, int port);
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua::sync
