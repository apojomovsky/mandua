#pragma once

#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <vector>

/** @brief Many who connect to a port of this computer and say nothing. */
class Crowd {
 public:
  /** @brief Connects.
   * @param port Port.
   * @param many How many.
   */
  Crowd(int port, int many) {
    sockaddr_in place = {};
    place.sin_family = AF_INET;
    place.sin_port = htons(static_cast<std::uint16_t>(port));
    place.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int i = 0; i < many; ++i) {
      const int one = socket(AF_INET, SOCK_STREAM, 0);
      if (one < 0) continue;
      sockets_.push_back(one);
      static_cast<void>(
          connect(one, reinterpret_cast<sockaddr*>(&place), sizeof(place)));
    }
  }
  ~Crowd() {
    for (const int one : sockets_) close(one);
  }
  Crowd(const Crowd&) = delete;
  Crowd& operator=(const Crowd&) = delete;

  /** @brief Counts those that the other side keeps. */
  [[nodiscard]] int Open() const {
    int open = 0;
    for (const int one : sockets_) {
      char c = 0;
      const auto got = recv(one, &c, 1, MSG_PEEK | MSG_DONTWAIT);
      if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) ++open;
    }
    return open;
  }

 private:
  std::vector<int> sockets_;
};
#endif
