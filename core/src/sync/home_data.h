#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace mandua::sync {

/** @brief What serves a folder in this computer. */
struct Served {
  /** @brief Name of the folder of its data. */
  std::string name;
  /** @brief Port that it got the first time. */
  int port = 0;
};

/** @brief Returns how this computer reaches its own server. */
std::string UrlHere(int port);
/** @brief Returns the name or address in the URL of a server, as 192.0.2.50 in
 * `https://192.0.2.50:8787`. */
std::string HostOf(const std::string& url);
/** @brief Returns the folder of data called @p name. */
std::filesystem::path ServedData(const std::string& name);
/** @brief Returns what serves @p root in this computer, used or not. */
std::optional<Served> FindServed(const std::filesystem::path& root);
/** @brief Remembers what serves @p root. */
void KeepServed(const std::filesystem::path& root, const Served& served);
/** @brief Makes the next HomeServer of @p root begin anew. Its data stays. */
void ForgetServed(const std::filesystem::path& root);

/** @brief Keeps the data of a server as it is, whichever program serves it:
 * devices can read, and what they write is refused, so they try again later.
 * It survives the program, as what was written after would be lost. */
class Held {
 public:
  /** @brief Begins. @p database is that of the server. */
  explicit Held(std::filesystem::path database);
  /** @brief Lets devices write again, unless Keep was called. */
  ~Held();
  Held(const Held&) = delete;
  Held& operator=(const Held&) = delete;
  /** @brief Leaves it so for ever, as another server took its place. */
  void Keep() { kept_ = true; }

  /** @brief Tells whether @p database is held. */
  static bool Is(const std::filesystem::path& database);
  /** @brief Ends it, also if the program that began it was killed. */
  static void End(const std::filesystem::path& database);

 private:
  const std::filesystem::path database_;
  bool kept_ = false;
};

/** @brief Makes @p root use the same server at another address, which has all
 * that this one had. */
void MoveServer(const std::filesystem::path& root, const std::string& url);

}  // namespace mandua::sync
