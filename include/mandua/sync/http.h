#pragma once

#include <memory>
#include <string>

#include "mandua/sync/remote.h"

namespace mandua::sync {

/** @brief Serves a Remote over HTTP to holders of a token. */
class HttpServer {
 public:
  /** @brief Prepares a server.
   * @param storage Storage to expose; must outlive the server.
   * @param token Secret clients must present, at least 16 bytes.
   * @throws std::invalid_argument if the token is too short.
   */
  HttpServer(Remote& storage, std::string token);

  /** @brief Stops the server. */
  ~HttpServer();

  /** @brief Claims an address.
   * @param host Interface to listen on.
   * @param port Port, or 0 for any free one.
   * @return Port claimed.
   * @throws std::runtime_error if the address is unavailable.
   */
  int Bind(const std::string& host, int port);

  /** @brief Answers requests until Stop is called. Requires Bind. */
  void Serve();

  /** @brief Makes Serve return; callable from another thread. */
  void Stop();

  /** @brief Waits until Serve is answering, for callers on another thread. */
  void WaitUntilReady();

 private:
  /** @brief HTTP library state. */
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Connects to a server.
 * @param url `https://host[:port][/prefix]`, or `http://` for loopback hosts.
 * @param token Secret of the server.
 * @param allow_http Whether to accept unencrypted HTTP to other hosts.
 * @return Client for the server.
 * @throws std::invalid_argument if the URL is unusable or unsafe.
 */
[[nodiscard]] std::unique_ptr<Remote> ConnectHttp(const std::string& url,
                                                  const std::string& token,
                                                  bool allow_http);

}  // namespace mandua::sync
