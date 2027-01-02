#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/language.h"
#include "mandua/sync/connection.h"

namespace mandua::sync {

/** @brief Largest file that is synchronized. */
inline constexpr std::uintmax_t kMaxFileBytes = 32U << 20U;

/** @brief Largest sealed object a server accepts. */
inline constexpr std::size_t kMaxObjectBytes = kMaxFileBytes + (64U << 10U);

/** @brief Largest sealed record a server accepts. */
inline constexpr std::size_t kMaxRecordBytes = 64U << 10U;

/** @brief No answer came from the server, as opposed to a refusal. */
class Unreachable : public std::runtime_error {
 public:
  /** @brief Tells that no answer came.
   * @param message Explanation for the user, in our words.
   * @param detail What the library said, for whoever looks for it.
   */
  explicit Unreachable(const std::string& message, std::string detail = {})
      : std::runtime_error(message), detail_(std::move(detail)) {}

  /** @brief Gets what the library said.
   * @return Its words, not translated; empty if there are none.
   */
  [[nodiscard]] const std::string& Detail() const { return detail_; }

 private:
  std::string detail_;
};

/** @brief The server does not let this device in, which has to be connected
 * again. */
class Refused : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief Somebody else answers where the server was, as if it was installed
 * anew. Nothing was sent to them. */
class Stranger : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief The server refuses this device, which another one removed. */
class Removed : public Refused {
 public:
  /** @brief Tells why.
   * @param message Explanation for the user.
   * @param change Change of key that the server gives as the reason.
   */
  Removed(const std::string& message, std::string change)
      : Refused(message), change_(std::move(change)) {}

  /** @brief Gets the reason.
   * @return Change of key, not checked.
   */
  [[nodiscard]] const std::string& Change() const { return change_; }

 private:
  std::string change_;
};

/** @brief The passphrase has to be given once, as after version 0.1.0. */
class Outdated : public Refused {
 public:
  using Refused::Refused;
};

/** @brief The vault key as the server keeps it: wrapped, never usable. */
struct VaultRecord {
  /** @brief Random identifier of the vault. */
  std::string id;
  /** @brief Salt of the passphrase derivation. */
  std::string salt;
  /** @brief Argon2id passes. */
  std::uint64_t operations = 0;
  /** @brief Argon2id memory in bytes. */
  std::uint64_t memory = 0;
  /** @brief Vault key sealed under the passphrase. */
  std::string passphrase_wrap;
  /** @brief Vault key sealed under the recovery key. */
  std::string recovery_wrap;
  /** @brief Public half of the lock; empty before version 0.1.0. */
  std::string lock = {};
  /** @brief Public half of the key that lets devices in; empty until the first
   * device connects after version 0.1.0. */
  std::string joining = {};
};

/** @brief An object the server holds. */
struct RemoteObject {
  /** @brief Keyed hash of the file path. */
  std::string id;
  /** @brief Revision of its latest version. */
  std::int64_t revision = 0;
};

/** @brief Latest version of an object. */
struct Blob {
  /** @brief Revision of this version. */
  std::int64_t revision = 0;
  /** @brief Sealed bytes. */
  std::string data;
};

/** @brief Where devices exchange sealed objects. */
class Remote {
 public:
  /** @brief Destroys the remote. */
  virtual ~Remote() = default;

  /** @brief Makes current and later requests fail; callable from any thread. */
  virtual void Cancel() {}

  /** @brief Gets the vault.
   * @return The vault, or an empty optional if none was created.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<VaultRecord> Vault() = 0;

  /** @brief Stores the vault, once.
   * @param vault Vault to store.
   * @return False if there already is one.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool CreateVault(const VaultRecord& vault) = 0;

  /** @brief Asks for what proves who can open the lock, for SetJoining.
   * @return A random value, sealed to the lock.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::string Challenge() = 0;

  /** @brief Tells the server which key lets devices in, once.
   * @param joining Public half.
   * @param proof Its hash, keyed with what Challenge gave.
   * @return False if it has another, or the proof is wrong.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool SetJoining(std::string_view joining, std::string_view proof) = 0;

  /** @brief Gets the changes of key.
   * @return All of them, from the one that brought the second key on.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::vector<std::string> Changes() = 0;

  /** @brief Stores the next change of key, and refuses from then on every
   * device that it does not keep. Invitations that were not used stop working.
   * @param change Change.
   * @param all Whether to refuse it if it forgets a device that is in, as one
   * that connected just before.
   * @return False if it is not the next one, as when another came first, if it
   * keeps a device that was removed, or if it forgets one.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool PutChange(std::string_view change, bool all) = 0;

  /** @brief Gets the devices that are in.
   * @return Their memberships, not checked.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::vector<std::string> Members() = 0;

  /** @brief Lets a device in, using up the invitation this was asked with.
   * @param membership What somebody with the passphrase signed for it.
   * @param credential Secret that it will present; only its hash is kept.
   * @return False if that device was removed, and needs another identity.
   * @throws std::invalid_argument if the membership is not good.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool Join(std::string_view membership,
                    std::string_view credential) = 0;

  /** @brief Lets one more device join, within a day.
   * @param invitation Secret that it will present; only its hash is kept.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual void Invite(std::string_view invitation) = 0;

  /** @brief Lists every object.
   * @return Identifiers with their latest revisions.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::vector<RemoteObject> List() = 0;

  /** @brief Gets an object.
   * @param id Object identifier.
   * @return Latest version, or an empty optional if unknown.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<Blob> Get(std::string_view id) = 0;

  /** @brief Writes an object if it has not moved on.
   * @param id Object identifier.
   * @param base Revision being replaced; 0 for a new object.
   * @param data Sealed bytes.
   * @return New revision, or an empty optional if `base` is not current.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<std::int64_t> Put(std::string_view id,
                                          std::int64_t base,
                                          std::string_view data) = 0;

  /** @brief Gives an object a new revision, as it is, so that every device
   * looks at it again. Whoever finds it damaged cannot tell which of the others
   * has it.
   * @param id Identifier of the object.
   * @param base Revision that was found damaged.
   * @return The new revision; empty if it has moved on.
   */
  virtual std::optional<std::int64_t> ShowAgain(std::string_view id,
                                                std::int64_t base) = 0;

  /** @brief Lists the records: sealed objects apart from the files, which
   * earlier versions do not know.
   * @return Identifiers with their latest revisions, or an empty optional if
   * the server is of an earlier version.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<std::vector<RemoteObject>> ListRecords() {
    return std::nullopt;
  }

  /** @brief Gets a record.
   * @param id Record identifier.
   * @return Latest version, or an empty optional if unknown.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<Blob> GetRecord(std::string_view id) {
    static_cast<void>(id);
    return std::nullopt;
  }

  /** @brief Writes a record if it has not moved on. Nobody is told.
   * @param id Record identifier.
   * @param base Revision being replaced; 0 for a new record.
   * @param data Sealed bytes, up to `kMaxRecordBytes`.
   * @return New revision, or an empty optional if `base` is not current.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<std::int64_t> PutRecord(std::string_view id,
                                                std::int64_t base,
                                                std::string_view data) {
    static_cast<void>(id);
    static_cast<void>(base);
    static_cast<void>(data);
    return std::nullopt;
  }

  /** @brief Tells where the server was found, if its address changed.
   * @return Its new address, which proved to be the same server if it answered;
   * empty if it is where it was.
   */
  virtual std::string FoundAt() { return {}; }

  /** @brief Tells which build the last answer came from.
   * @return What BuildStamp() says there; empty if it did not answer yet, or if
   * the app does not update it.
   */
  virtual std::string BuildThere() { return {}; }

  /** @brief Asks how this remote is found from other networks.
   * @return Nothing if it cannot be, or is of an earlier version.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<Away> WhereAway() { return std::nullopt; }

  /** @brief Chooses the relays for all devices.
   * @param relays Addresses; none to synchronize only at home.
   * @throws std::runtime_error if the server does not take them.
   */
  virtual void ChooseRelays(const std::vector<std::string>& relays) {
    static_cast<void>(relays);
    throw std::runtime_error(
        Tr("Your always-on device has an earlier version of Mandu'a. Update it "
           "first"));
  }

  /** @brief Waits until something is newer than a revision, or for a while.
   * @param since Revision up to which everything is known.
   * @return Latest revision, which may still be that one, or an empty optional
   * if this remote cannot tell now.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::optional<std::int64_t> WaitForChange(std::int64_t since) {
    static_cast<void>(since);
    return std::nullopt;
  }
};

}  // namespace mandua::sync
