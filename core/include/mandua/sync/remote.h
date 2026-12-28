#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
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
  using std::runtime_error::runtime_error;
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
