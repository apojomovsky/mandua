#pragma once

#include <string>
#include <thread>

#include "mandua/sync/connection.h"
#include "mandua/sync/http.h"
#include "mandua/sync/identity.h"
#include "mandua/sync/server_store.h"

#include "test_directory.h"

/** @brief A server with its own certificate, on a loopback port. */
struct TestServer {
  TestServer() { http.WaitUntilReady(); }
  ~TestServer() { Stop(); }
  TestServer(const TestServer&) = delete;
  TestServer& operator=(const TestServer&) = delete;

  /** @brief Stops answering. */
  void Stop() {
    if (!thread.joinable()) return;
    http.Stop();
    thread.join();
  }

  /** @brief Gets what a code of the server carries.
   * @return Access with the right token and fingerprint.
   */
  [[nodiscard]] mandua::sync::ServerAccess Access() const {
    return {"https://127.0.0.1:" + std::to_string(port), identity.token, false,
            mandua::sync::Fingerprint(identity)};
  }

  /** @brief Gets the code of the server.
   * @return Connection code.
   */
  [[nodiscard]] std::string Code() const {
    return mandua::sync::ConnectionCode(Access());
  }

  TemporaryDirectory directory;
  mandua::sync::ServerStore store{directory.Path() / "server.sqlite"};
  mandua::sync::Identity identity = mandua::sync::NewIdentity();
  mandua::sync::HttpServer http{store, identity};
  int port = http.Bind("127.0.0.1", 0);
  std::thread thread{[this] {
    http.Serve();
  }};
};
