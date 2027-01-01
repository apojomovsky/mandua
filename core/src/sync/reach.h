#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/sync/connection.h"

struct mandua_reach;

namespace mandua::sync {

/** @brief How many relays are kept at most. */
inline constexpr std::size_t kMostRelays = 8;

/** @brief A way between this computer and another network, over relays. What
 * goes through has its own encryption and credential: nothing here is believed.
 */
class Reach {
 public:
  /** @brief How it is connected. */
  enum class Way {
    kNone,
    /** @brief To a relay, or through it. */
    kRelay,
    /** @brief Straight to the other device. */
    kDirect
  };

  /** @brief Tells whether this installation can do it. Loads the library. */
  static bool IsPossible();

  /** @brief Gets what others find a device by.
   * @param secret 32 secret bytes.
   * @return Public half.
   */
  static std::string IdOf(std::string_view secret);

  /** @brief Lets others reach a server of this computer.
   * @param secret 32 secret bytes that this device is found by.
   * @param relays Relays to use; not empty.
   * @param address Where the server listens, as `host:port`.
   * @return The way, until it is destroyed.
   * @throws std::runtime_error if it cannot.
   */
  static std::unique_ptr<Reach> Serve(std::string_view secret,
                                      const std::vector<std::string>& relays,
                                      const std::string& address);

  /** @brief Opens a port of this computer that leads to another device. It
   * connects only once that is used.
   * @param away Device and relays.
   * @return The way, until it is destroyed.
   * @throws std::runtime_error if it cannot.
   */
  static std::unique_ptr<Reach> Open(const Away& away);

  /** @brief Ends it, in a second at most. */
  ~Reach();
  Reach(const Reach&) = delete;
  Reach& operator=(const Reach&) = delete;

  /** @brief Gets the port that Open opened. */
  [[nodiscard]] int Port() const { return port_; }
  /** @brief Gets how it is connected now. */
  [[nodiscard]] Way State() const;

 private:
  Reach(mandua_reach* reach, int port) : reach_(reach), port_(port) {}

  mandua_reach* reach_;
  int port_;
};

/** @brief Checks relays that a person or another device gave.
 * @param relays Addresses.
 * @return Whether they are few, and each is an `https://` address without
 * commas or tildes. One of this computer may be `http://`.
 */
bool AreRelays(const std::vector<std::string>& relays);

}  // namespace mandua::sync
