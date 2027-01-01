#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "mandua/sync/joiner.h"

namespace mandua::sync {

/** @brief What a code to connect a phone carries. */
struct PairingCode {
  /** @brief IPv4 address of the computer, in a local network. */
  std::string address;
  /** @brief Port where it waits. */
  std::uint16_t port = 0;
  /** @brief First 128 bits of the fingerprint of its key. */
  std::string fingerprint;
  /** @brief Secret of 40 bits that serves once. */
  std::string secret;

  /** @brief Compares all of it. */
  bool operator==(const PairingCode&) const = default;
};

/** @brief Writes a code to be typed.
 * @param code What it carries.
 * @return Nine groups of five letters and digits.
 * @throws std::invalid_argument if the address is not of a local network.
 */
[[nodiscard]] std::string WritePairingCode(const PairingCode& code);

/** @brief Writes the link that a QR code has, which opens the app.
 * @param code What it carries.
 * @return Link.
 * @throws std::invalid_argument as WritePairingCode.
 */
[[nodiscard]] std::string PairingLink(const PairingCode& code);

/** @brief Reads a code or a link.
 * @param text As it was typed: blanks, hyphens and lower case do not matter.
 * @return What it carries.
 * @throws std::invalid_argument if it is not whole, or leads out of the local
 * network.
 */
[[nodiscard]] PairingCode ReadPairingCode(std::string_view text);

/** @brief A device that asks to be let in. What it says of itself proves
 * nothing. */
struct PairingGuest {
  /** @brief Name that it gives itself. */
  std::string name;
  /** @brief Public key of its identity. */
  std::string public_key;
  /** @brief What the keys are sealed to for it. */
  std::string receiving;
  /** @brief Hash of its credential. */
  std::string credential;
};

/** @brief Waits for a device with a code, on the computer that lets it in. Safe
 * to call from several threads. */
class PairingHost {
 public:
  /** @brief How it goes. */
  enum class State {
    /** @brief The code waits for a device. */
    kWaiting,
    /** @brief A device shows its number, to be typed here. */
    kAsking,
    /** @brief It was let in, and has not taken what it was given yet. */
    kLetIn,
    /** @brief It took it. */
    kDone,
    /** @brief There were too many mistakes. Needs a new code. */
    kCancelled,
    /** @brief The code is too old. Needs a new one. */
    kExpired,
  };

  /** @brief Starts to listen, with a key of its own.
   * @param address IPv4 address of this computer in a local network.
   * @throws std::runtime_error if it cannot listen there.
   */
  explicit PairingHost(const std::string& address);

  /** @brief Stops listening. Who was not let in is not. */
  ~PairingHost();

  PairingHost(const PairingHost&) = delete;
  PairingHost& operator=(const PairingHost&) = delete;

  /** @brief Makes a code. The one before, and who used it, count no more.
   * @param lasts How long it serves.
   * @return Code.
   */
  PairingCode Offer(std::chrono::milliseconds lasts);

  /** @brief Tells how it goes.
   * @return State.
   */
  [[nodiscard]] State Now() const;

  /** @brief Gets who asks.
   * @return Nothing if nobody does.
   */
  [[nodiscard]] std::optional<PairingGuest> Guest() const;

  /** @brief Takes the number that the other device shows.
   * @param number Four digits as they were typed.
   * @param admit Makes what is given to the device, if the number is right. If
   * it throws, the device goes on waiting.
   * @return Whether the number was right. The third mistake cancels.
   */
  bool Enter(std::string_view number,
             const std::function<std::string(const PairingGuest&)>& admit);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Lets devices in, in the name of who typed the passphrase. */
class Doorkeeper {
 public:
  /** @brief Opens the vault of a connected folder.
   * @param root Notes directory.
   * @param passphrase Passphrase or recovery key. It is not kept.
   * @throws std::runtime_error if it is wrong, or the server fails.
   */
  Doorkeeper(const std::filesystem::path& root, std::string_view passphrase);

  /** @brief Forgets what came from the passphrase. */
  ~Doorkeeper();

  Doorkeeper(const Doorkeeper&) = delete;
  Doorkeeper& operator=(const Doorkeeper&) = delete;

  /** @brief Lets a device in.
   * @param guest Device.
   * @return What it needs, for PairingHost::Enter.
   * @throws std::runtime_error if the server fails.
   */
  [[nodiscard]] std::string Admit(const PairingGuest& guest);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Asks a computer to be let in, on the device that is new. */
class PairingVisit {
 public:
  /** @brief Prepares to ask.
   * @param code What was scanned or typed.
   */
  explicit PairingVisit(PairingCode code);

  /** @brief Gives up. */
  ~PairingVisit();

  PairingVisit(const PairingVisit&) = delete;
  PairingVisit& operator=(const PairingVisit&) = delete;

  /** @brief Uses the code.
   * @param name Name of this device.
   * @return Number to show, to be typed on the computer.
   * @throws std::runtime_error if that is not the computer of the code, or the
   * code serves no more.
   */
  [[nodiscard]] std::string Ask(const std::string& name);

  /** @brief Waits until somebody types the number, and joins with what the
   * computer gives.
   * @param root Notes directory of this device.
   * @return Who can tell whether notes are combined, and save the connection.
   * @throws std::runtime_error if it was not let in, or Cancel was called.
   */
  [[nodiscard]] std::unique_ptr<Joiner> Enter(
      const std::filesystem::path& root);

  /** @brief Makes what runs fail; callable from any thread. */
  void Cancel();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua::sync
