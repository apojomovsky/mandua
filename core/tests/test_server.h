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
  /** @brief Credential of a device that is in already. */
  static constexpr const char* kCredential =
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

  TestServer() {
    store.Join("a-device", kCredential);
    http.WaitUntilReady();
  }
  ~TestServer() { Stop(); }
  TestServer(TestServer&) = delete;
  TestServer& operator=(TestServer&) = delete;

  /** @brief Stops answering. */
  void Stop() {
    if (!thread.joinable()) return;
    http.Stop();
    thread.join();
  }

  /** @brief Gets the access of a device that is in already.
   * @return Access with its credential and the right fingerprint.
   */
  [[nodiscard]] mandua::sync::ServerAccess Access() const {
    return {"https://127.0.0.1:" + std::to_string(port), kCredential, false,
            mandua::sync::Fingerprint(identity)};
  }

  /** @brief Makes a code for one more device, as the server does.
   * @return Connection code.
   */
  [[nodiscard]] std::string Code() {
    auto access = Access();
    access.token = mandua::sync::NewInvitation();
    store.Invite(access.token);
    return mandua::sync::ConnectionCode(access);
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
