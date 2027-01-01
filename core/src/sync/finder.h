#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace mandua::sync {

/** @brief Returns the four bytes of @p address if it is one of a local network
 * or of this computer. */
std::optional<std::string> LocalAddress(const std::string& address);

/** @brief Answers to who looks in the local network for a server that they
 * know, and to nobody else. */
class Beacon {
 public:
  /**
   * @brief Starts to answer. If it cannot, nobody finds it this way.
   * @param fingerprint Fingerprint of the key of the server.
   * @param port Port of the server; this uses the same number of UDP.
   */
  Beacon(std::string fingerprint, int port);
  /** @brief Stops. */
  ~Beacon();
  Beacon(const Beacon&) = delete;
  Beacon& operator=(const Beacon&) = delete;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/**
 * @brief Looks for a server in the local network.
 * @param fingerprint Fingerprint of its key. Who listens does not learn it.
 * @param port Its port.
 * @param longest How long to wait.
 * @param target Whom to ask; all of the network unless told otherwise.
 * @return Its IPv4 address, which the key has to confirm on connecting.
 */
std::optional<std::string> FindAtHome(
    const std::string& fingerprint, int port, std::chrono::milliseconds longest,
    const std::string& target = "255.255.255.255");

}  // namespace mandua::sync
