#include "sync/connections.h"

#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#include <algorithm>
#include <iterator>

namespace mandua::sync {
namespace {

// Enough to greet from a phone far away.
constexpr std::chrono::milliseconds kTime{500};

}  // namespace

int Connections::Index() {
  static const int index =
      SSL_get_ex_new_index(0, nullptr, nullptr, nullptr, Forget);
  return index;
}

void Connections::Watch(SSL_CTX& context) {
  SSL_CTX_set_app_data(&context, this);
  static_cast<void>(Index());
  // Called before anything of the connection is read.
  SSL_CTX_set_info_callback(
      &context, [](const SSL* connection, int where, int /*result*/) {
        if ((where & SSL_CB_HANDSHAKE_START) == 0) return;
        auto* self = static_cast<Connections*>(
            SSL_CTX_get_app_data(SSL_get_SSL_CTX(connection)));
        // It is given as const, but is that of the thread that called.
        self->Meet(const_cast<SSL*>(connection));
      });
}

void Connections::Meet(SSL* connection) {
  if (SSL_get_ex_data(connection, Index()) != nullptr) return;
  SSL_set_ex_data(connection, Index(), this);
  std::unique_lock lock(mutex_);
  while (inside_.size() >= most_) {
    const auto oldest = inside_.front();
    const auto end = oldest.came + kTime;
    if (std::chrono::steady_clock::now() < end) {
      left_.wait_until(lock, end);
      continue;
    }
    Shut(oldest.connection);
    inside_.pop_front();
  }
  inside_.push_back({connection, std::chrono::steady_clock::now()});
  if (ending_) Shut(connection);
}

void Connections::Shut(const SSL* connection) {
  const auto socket = SSL_get_fd(connection);
#ifdef _WIN32
  shutdown(static_cast<SOCKET>(socket), SD_BOTH);
#else
  shutdown(socket, SHUT_RDWR);
#endif
}

bool Connections::Drop(const SSL* connection) {
  for (auto at = known_.begin(); at != known_.end();) {
    at->second.remove(connection);
    at = at->second.empty() ? known_.erase(at) : std::next(at);
  }
  return inside_.remove_if([connection](const Newcomer& each) {
    return each.connection == connection;
  }) != 0;
}

void Connections::Know(const SSL* connection, const std::string& who) {
  if (connection == nullptr) return;
  bool left = false;
  {
    const std::lock_guard lock(mutex_);
    const auto at = known_.find(who);
    if (at != known_.end() && std::find(at->second.begin(), at->second.end(),
                                        connection) != at->second.end()) {
      return;
    }
    left = Drop(connection);
    auto& theirs = known_[who];
    theirs.push_back(connection);
    if (theirs.size() > each_) {
      Shut(theirs.front());
      theirs.pop_front();
    }
  }
  if (left) left_.notify_all();
}

std::vector<std::string> Connections::Who() {
  const std::lock_guard lock(mutex_);
  std::vector<std::string> all;
  for (const auto& [who, theirs] : known_) all.push_back(who);
  return all;
}

void Connections::Close(const std::string& who) {
  const std::lock_guard lock(mutex_);
  const auto at = known_.find(who);
  if (at == known_.end()) return;
  for (const auto* connection : at->second) Shut(connection);
}

void Connections::CloseAll() {
  const std::lock_guard lock(mutex_);
  ending_ = true;
  for (const auto& each : inside_) Shut(each.connection);
  for (const auto& [who, theirs] : known_) {
    for (const auto* connection : theirs) Shut(connection);
  }
}

void Connections::Forget(void* parent, void* self, CRYPTO_EX_DATA* /*data*/,
                         int /*index*/, long /*number*/, void* /*pointer*/) {
  if (self == nullptr) return;
  auto* connections = static_cast<Connections*>(self);
  bool left = false;
  {
    const std::lock_guard lock(connections->mutex_);
    left = connections->Drop(static_cast<const SSL*>(parent));
  }
  if (left) connections->left_.notify_all();
}

}  // namespace mandua::sync
