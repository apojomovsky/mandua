#pragma once

// The HTTP library, the same for all who use it.
#ifdef _WIN32
// Its way to look up names with a time limit confuses two kinds of addresses.
#undef CPPHTTPLIB_USE_NON_BLOCKING_GETADDRINFO

#include <winsock2.h>

#include <algorithm>
#include <atomic>

// Whether the request of this thread was cancelled, while there is one.
inline thread_local const std::atomic<bool>* request_cancelled = nullptr;

// Waits like WSAPoll, but not for a request that was cancelled: on Windows,
// closing the connection from another thread does not end the wait, and the app
// could not close.
inline int PollUntilCancelled(WSAPOLLFD* sockets, ULONG count, int timeout) {
  constexpr int kSlice = 50;
  if (request_cancelled == nullptr) return WSAPoll(sockets, count, timeout);
  // A negative limit is none.
  for (int left = timeout; !*request_cancelled;) {
    const int slice = left < 0 ? kSlice : std::min(left, kSlice);
    const int ready = WSAPoll(sockets, count, slice);
    if (ready != 0) return ready;
    if (left >= 0 && (left -= slice) == 0) return 0;
  }
  WSASetLastError(WSAECONNABORTED);
  return SOCKET_ERROR;
}
// The library waits with this. It is only included from here.
#define WSAPoll PollUntilCancelled
#endif
// How many wait to be let in; with the 5 of the library, a rush turns devices
// away.
#define CPPHTTPLIB_LISTEN_BACKLOG 512
#include <httplib.h>
#ifdef _WIN32
#undef WSAPoll
#endif
