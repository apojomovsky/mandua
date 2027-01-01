#pragma once

#include <sodium.h>
#include <sqlite3.h>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <thread>

#include "mandua/sync/connection.h"
#include "mandua/sync/http.h"
#include "mandua/sync/identity.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"

#include "test_directory.h"

/** @brief A server with its own certificate, on a loopback port. */
struct TestServer {
  /** @brief Credential that no device has, unless a test lets it in. */
  static constexpr const char* kCredential =
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

  /** @brief Starts it.
   * @param asks Whether nobody chose yet what to do away from home; otherwise
   * it is only at home.
   */
  explicit TestServer(bool asks = false) {
    if (!asks) store.KeepRelays({});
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

  /** @brief Gets how to reach it.
   * @return Access with kCredential and the right fingerprint.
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
    access.away = mandua::sync::WayTo(store, identity);
    return mandua::sync::ConnectionCode(access);
  }

  /** @brief Connects a folder as people do, creating the vault if it is new.
   * @param root Folder.
   * @param passphrase Passphrase of the vault.
   * @return What the folder keeps.
   */
  mandua::sync::DeviceConfig Connect(const std::filesystem::path& root,
                                     const std::string& passphrase) {
    mandua::sync::Joiner joiner(root,
                                mandua::sync::ParseConnectionCode(Code()));
    if (joiner.HasVault()) {
      joiner.Unlock(passphrase);
    } else {
      joiner.Create(passphrase, {1, 8U << 10U});
    }
    joiner.Save();
    return mandua::sync::LoadConfig(root).value();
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
