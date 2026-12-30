#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
  /** @brief Public half of the lock; empty in the earlier form, in which the
   * wraps hold no secret half. */
  std::string lock = {};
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

  /** @brief Stores the vault in place of one of the earlier form, once.
   * @param vault The same vault, with a lock.
   * @return False if the one there has a lock already, or is another.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool RenewVault(const VaultRecord& vault) = 0;

  /** @brief Gets the changes of key.
   * @return All of them, from the one that brought the second key on.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual std::vector<std::string> Changes() = 0;

  /** @brief Stores the next change of key, and refuses from then on the device
   * that it removes. Invitations that were not used stop working.
   * @param change Change.
   * @return False if it is not the next one, as when another came first.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool PutChange(std::string_view change) = 0;

  /** @brief Lets a device in, using up the invitation this was asked with.
   * @param id Identifier of the device.
   * @param credential Secret that it will present; only its hash is kept. Empty
   * for a device that is in already, which goes on with the one it has.
   * @return False if that device was removed, and needs another identity.
   * @throws std::runtime_error if the server cannot be used.
   */
  virtual bool Join(std::string_view id, std::string_view credential) = 0;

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
