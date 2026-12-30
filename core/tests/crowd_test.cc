// Many connections that say nothing do not leave the devices out.

#ifndef _WIN32

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "known_server.h"

namespace {

int Dial(int port) {
  const int dialed = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(static_cast<std::uint16_t>(port));
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  REQUIRE(connect(dialed, reinterpret_cast<sockaddr*>(&to), sizeof(to)) == 0);
  return dialed;
}

}  // namespace

TEST_CASE("connections that say nothing do not leave the devices out") {
  KnownServer server;
  const auto device = mandua::sync::Connect(server.Access());
  device->List();
  std::vector<int> idle;
  for (int i = 0; i < 300; ++i) idle.push_back(Dial(server.port));
  const auto start = std::chrono::steady_clock::now();
  // One that was in, and one that comes.
  device->List();
  mandua::sync::Connect(server.Access())->List();
  const auto took = std::chrono::steady_clock::now() - start;
  for (const int each : idle) close(each);
  CHECK(took < std::chrono::seconds(6));
}

#endif
