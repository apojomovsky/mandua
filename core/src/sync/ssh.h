#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>

namespace mandua::sync {

/** @brief Nobody answered, or the connection was cut. */
class NoAnswer : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief The other computer did not accept the user and password. */
class NotLetIn : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief Another key than the one of before answered. */
class OtherKey : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief Somebody gave up. */
class Cancelled : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief Runs commands in another computer with the ssh of this one. It
 * accepts any key the first time, keeps it, and refuses another one later. */
class Ssh {
 public:
  /** @brief Whom to ask. */
  struct Place {
    /** @brief Name or IPv4 address. */
    std::string host;
    /** @brief Port of its ssh. */
    int port = 22;
    /** @brief User there. */
    std::string user;
    /** @brief Password there; empty to enter with the keys of the user. */
    std::string password;
    /** @brief Whether only its key of now counts: see ForgetKey. */
    bool anew = false;
  };
  /** @brief What came out of a command. */
  struct Answer {
    /** @brief How it ended. */
    int status = 0;
    /** @brief What it printed. */
    std::string output;
    /** @brief What it printed as errors. */
    std::string error;
  };

  /**
   * @brief Prepares to connect.
   * @param program The ssh to run.
   * @param place Whom to ask.
   * @param cancelled Ends what runs, once it is true.
   */
  Ssh(std::string program, Place place, const std::atomic<bool>& cancelled);
  /** @brief Forgets the password. */
  ~Ssh();
  Ssh(const Ssh&) = delete;
  Ssh& operator=(const Ssh&) = delete;

  /**
   * @brief Forgets the key that this app kept of a computer, so that the next
   * one that answers is taken. Only for who knows that it was installed anew.
   * @param place Which one.
   */
  static void ForgetKey(const Place& place);

  /** @brief Tells whether this system can do it. */
  static bool IsPossible();

  /**
   * @brief Runs a script of sh there.
   * @param script Its text, which no other program of that computer sees.
   * @return How it ended, whatever it was.
   * @throws NoAnswer, NotLetIn, OtherKey or Cancelled.
   */
  Answer Run(const std::string& script) const;

  /**
   * @brief Copies a file there, for the user alone.
   * @param file File of this computer.
   * @param to Where, from the home directory there; letters that mean something
   * to a shell are not allowed.
   * @param sent Told how many bytes went; may be empty.
   * @throws std::runtime_error also if it cannot be written there.
   */
  void Copy(const std::filesystem::path& file, const std::string& to,
            const std::function<void(std::uintmax_t)>& sent) const;

 private:
  Answer Start(const std::string& command, std::istream& input,
               const std::function<void(std::uintmax_t)>& sent) const;

  const std::string program_;
  Place place_;
  // Systems without ssh have no use for it.
  [[maybe_unused]] const std::atomic<bool>& cancelled_;
};

}  // namespace mandua::sync
