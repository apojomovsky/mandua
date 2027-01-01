// How a device finds its server again when the address changed:
//   question  "mandua?" + 16 random bytes + their keyed hash
//   answer    "mandua!" + the keyed hash of the same bytes, for answers
// The key is the fingerprint, which only the devices of the user have. So the
// question tells nobody whose it is, and nobody else can tell who answers.
#include "sync/finder.h"

#include <sodium.h>

#include <array>
#include <atomic>
#include <string_view>
#include <thread>
#include <utility>

#include "sync/crypto.h"
#include "sync/http_library.h"

namespace mandua::sync {
namespace {

using Clock = std::chrono::steady_clock;

constexpr std::string_view kQuestion = "mandua?";
constexpr std::string_view kAnswer = "mandua!";
constexpr std::size_t kNonceBytes = 16;
constexpr std::size_t kHashBytes = 32;
constexpr std::size_t kLongest = 128;

// An open socket for datagrams.
class Datagrams {
 public:
  Datagrams() : socket_(::socket(AF_INET, SOCK_DGRAM, 0)) {}
  ~Datagrams() {
    if (!IsOpen()) return;
#ifdef _WIN32
    closesocket(socket_);
#else
    close(socket_);
#endif
  }
  Datagrams(const Datagrams&) = delete;
  Datagrams& operator=(const Datagrams&) = delete;

  [[nodiscard]] bool IsOpen() const { return socket_ != INVALID_SOCKET; }

  bool Listen(int port) const {
    sockaddr_in here = {};
    here.sin_family = AF_INET;
    here.sin_port = htons(static_cast<std::uint16_t>(port));
    here.sin_addr.s_addr = htonl(INADDR_ANY);
    return IsOpen() && bind(socket_, reinterpret_cast<const sockaddr*>(&here),
                            sizeof(here)) == 0;
  }

  void AllowBroadcast() const {
    const int yes = 1;
    setsockopt(socket_, SOL_SOCKET, SO_BROADCAST,
               reinterpret_cast<const char*>(&yes), sizeof(yes));
  }

  void Send(const std::string& text, const sockaddr_in& to) const {
    if (!IsOpen()) return;
    sendto(socket_, text.data(), static_cast<Length>(text.size()), 0,
           reinterpret_cast<const sockaddr*>(&to), sizeof(to));
  }

  // Empty if nothing came in that time.
  std::string Receive(std::chrono::milliseconds longest,
                      sockaddr_in* from) const {
#ifdef _WIN32
    const DWORD wait = static_cast<DWORD>(longest.count());
#else
    const timeval wait = {
        static_cast<time_t>(longest.count() / 1000),
        static_cast<suseconds_t>(longest.count() % 1000 * 1000)};
#endif
    setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char*>(&wait), sizeof(wait));
    std::array<char, kLongest> buffer = {};
    socklen_t size = sizeof(*from);
    const auto got =
        recvfrom(socket_, buffer.data(), static_cast<Length>(buffer.size()), 0,
                 reinterpret_cast<sockaddr*>(from), &size);
    if (got <= 0) return {};
    return {buffer.data(), static_cast<std::size_t>(got)};
  }

 private:
#ifdef _WIN32
  using Length = int;
#else
  using Length = std::size_t;
#endif
  socket_t socket_;
};

std::string Proof(std::string_view kind, std::string_view nonce,
                  std::string_view fingerprint) {
  return Hash(std::string(kind) + std::string(nonce), fingerprint);
}

bool Same(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
         sodium_memcmp(a.data(), b.data(), a.size()) == 0;
}

sockaddr_in PlaceOf(const std::string& address, int port) {
  sockaddr_in place = {};
  place.sin_family = AF_INET;
  place.sin_port = htons(static_cast<std::uint16_t>(port));
  inet_pton(AF_INET, address.c_str(), &place.sin_addr);
  return place;
}

}  // namespace

std::optional<std::string> LocalAddress(const std::string& address) {
  in_addr parsed = {};
  if (inet_pton(AF_INET, address.c_str(), &parsed) != 1) return std::nullopt;
  std::string bytes(reinterpret_cast<const char*>(&parsed), sizeof(parsed));
  const auto at = [&bytes](std::size_t i) {
    return static_cast<unsigned char>(bytes[i]);
  };
  const bool local =
      at(0) == 10 || at(0) == 127 || (at(0) == 172 && at(1) / 16 == 1) ||
      (at(0) == 192 && at(1) == 168) || (at(0) == 169 && at(1) == 254);
  if (!local) return std::nullopt;
  return bytes;
}

struct Beacon::Impl {
  std::string fingerprint;
  int port = 0;
  Datagrams socket;
  std::atomic<bool> stopping = false;
  std::thread thread;

  void Answer() const {
    // If the word to stop is lost, it stops after this.
    constexpr auto long_time = std::chrono::seconds(5);
    while (!stopping) {
      sockaddr_in from = {};
      const auto asked = socket.Receive(long_time, &from);
      if (asked.size() != kQuestion.size() + kNonceBytes + kHashBytes ||
          !asked.starts_with(kQuestion)) {
        continue;
      }
      const auto nonce =
          std::string_view(asked).substr(kQuestion.size(), kNonceBytes);
      if (!Same(std::string_view(asked).substr(kQuestion.size() + kNonceBytes),
                Proof(kQuestion, nonce, fingerprint))) {
        continue;
      }
      // Shorter than the question, so of no use to flood somebody else.
      socket.Send(std::string(kAnswer) + Proof(kAnswer, nonce, fingerprint),
                  from);
    }
  }
};

Beacon::Beacon(std::string fingerprint, int port)
    : impl_(std::make_unique<Impl>()) {
  Initialize();
  impl_->fingerprint = std::move(fingerprint);
  impl_->port = port;
  if (!impl_->socket.Listen(port)) return;
  impl_->thread = std::thread([impl = impl_.get()] {
    impl->Answer();
  });
}

Beacon::~Beacon() {
  if (!impl_->thread.joinable()) return;
  impl_->stopping = true;
  // Ends the wait, which closing the socket does not do everywhere.
  Datagrams().Send("stop", PlaceOf("127.0.0.1", impl_->port));
  impl_->thread.join();
}

std::optional<std::string> FindAtHome(const std::string& fingerprint, int port,
                                      std::chrono::milliseconds longest,
                                      const std::string& target) {
  constexpr int questions = 3;
  const Datagrams socket;
  if (!socket.IsOpen()) return std::nullopt;
  socket.AllowBroadcast();
  const auto nonce = RandomBytes(kNonceBytes);
  const auto question =
      std::string(kQuestion) + nonce + Proof(kQuestion, nonce, fingerprint);
  const auto expected =
      std::string(kAnswer) + Proof(kAnswer, nonce, fingerprint);
  const auto place = PlaceOf(target, port);
  for (int i = 0; i < questions; ++i) {
    // One may be lost, above all over Wi-Fi.
    socket.Send(question, place);
    const auto until = Clock::now() + longest / questions;
    while (true) {
      const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
          until - Clock::now());
      if (left.count() <= 0) break;
      sockaddr_in from = {};
      if (!Same(socket.Receive(left, &from), expected)) continue;
      std::array<char, INET_ADDRSTRLEN> text = {};
      if (inet_ntop(AF_INET, &from.sin_addr, text.data(), text.size()) ==
              nullptr ||
          !LocalAddress(text.data())) {
        continue;
      }
      return std::string(text.data());
    }
  }
  return std::nullopt;
}

}  // namespace mandua::sync
