#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "mandua/sync/connection.h"
#include "mandua/sync/identity.h"
#include "mandua/sync/remote.h"
#include "mandua/sync/server_store.h"

namespace mandua::sync {

/** @brief Serves a storage over HTTP to the devices that joined it. */
class HttpServer {
 public:
  /** @brief Prepares a server that only speaks HTTPS, with its own certificate.
   * @param storage Storage to expose; must outlive the server.
   * @param identity Its certificate.
   * @throws std::runtime_error if the certificate cannot be used.
   */
  HttpServer(ServerStore& storage, const Identity& identity);

  /** @brief Prepares a server without encryption, for use behind a proxy.
   * @param storage Storage to expose; must outlive the server.
   * @param token Secret with which any device may join, at least 16 bytes.
   * @throws std::invalid_argument if the token is too short.
   */
  HttpServer(ServerStore& storage, const std::string& token);

  /** @brief Stops the server. */
  ~HttpServer();

  /** @brief Claims an address.
   * @param host Interface to listen on.
   * @param port Port, or 0 for any free one.
   * @return Port claimed.
   * @throws std::runtime_error if the address is unavailable.
   */
  int Bind(const std::string& host, int port);

  /** @brief Lets the devices of the user find it again in the local network
   * when its address changes. After Bind, and only with a certificate and if
   * others can reach it.
   * @param waiting File that, while it is there, says that nobody uses the
   * server yet. Then nobody finds it, over a relay either, as the one that it
   * takes the place of may still answer. The first device that writes
   * something removes the file. May be empty.
   */
  void LetItBeFound(const std::filesystem::path& waiting = {});

  /** @brief Tells the devices of the user which build this is, so that they can
   * offer to update it. Before Serve.
   * @param stamp What BuildStamp() says.
   */
  void TellBuild(std::string stamp);

  /** @brief Answers requests until Stop is called. Requires Bind. */
  void Serve();

  /** @brief Makes Serve return; callable from another thread. */
  void Stop();

  /** @brief Waits until Serve is answering, for callers on another thread. */
  void WaitUntilReady();

 private:
  void Prepare(ServerStore& storage, const std::string& token);

  /** @brief HTTP library state. */
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Gets how others find an always-on device from other networks, for the
 * codes that it makes.
 * @param storage Its storage.
 * @param identity Its certificate.
 * @return Nothing to find it by if this installation cannot do that.
 */
[[nodiscard]] Away WayTo(ServerStore& storage, const Identity& identity);

/** @brief Connects to a server.
 * @param server Address and secrets. Its address may be `http://` for loopback
 * hosts, or for any if that was accepted.
 * @return Client for the server.
 * @throws std::invalid_argument if the URL is unusable or unsafe.
 */
[[nodiscard]] std::unique_ptr<Remote> Connect(const ServerAccess& server);

}  // namespace mandua::sync
