#pragma once

#include <openssl/ssl.h>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <list>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace mandua::sync {

/** @brief The connections of a server.
 *
 * Each connection takes a thread, so many would leave none for the devices:
 * neither of those who say nothing, nor of a device that was stolen.
 * For those who say nothing There is place for some, and when it is full
 * whoever comes waits for the oldest to have had its time, and that one is
 * closed: a device shows its credential at once. Addresses are not looked at,
 * as behind a proxy all of them are the same.
 */
class Connections {
 public:
  /** @brief Starts with none.
   * @param newcomers How many may be there without showing who they are.
   * @param each How many each one that is known may have.
   */
  Connections(std::size_t newcomers, std::size_t each)
      : most_(newcomers), each_(each) {}
  Connections(const Connections&) = delete;
  Connections& operator=(const Connections&) = delete;

  /** @brief Follows the connections of a server.
   * @param context Its context, which this has to outlive.
   */
  void Watch(SSL_CTX& context);

  /** @brief Tells that a connection has shown who it is. If that one has too
   * many, its oldest is closed.
   * @param connection The connection; may be null.
   * @param who What it showed.
   */
  void Know(const SSL* connection, const std::string& who);

  /** @brief Gets who has connections.
   * @return What each one showed.
   */
  std::vector<std::string> Who();

  /** @brief Closes all the connections of somebody.
   * @param who What it showed.
   */
  void Close(const std::string& who);

  /** @brief Closes all that there are and that come, as the server ends. */
  void CloseAll();

 private:
  static int Index();
  static void Forget(void* parent, void* self, CRYPTO_EX_DATA* data, int index,
                     long number, void* pointer);
  void Meet(SSL* connection);

  struct Newcomer {
    const SSL* connection;
    std::chrono::steady_clock::time_point came;
  };

  // Its thread finds it closed, and ends it. Under the mutex, as the socket is
  // still its own until Drop().
  static void Shut(const SSL* connection);
  // Forgets a connection. Returns whether it was a newcomer.
  bool Drop(const SSL* connection);

  const std::size_t most_;
  const std::size_t each_;
  std::mutex mutex_;
  std::condition_variable left_;
  bool ending_ = false;
  std::list<Newcomer> inside_;
  std::map<std::string, std::list<const SSL*>> known_;
};

}  // namespace mandua::sync
