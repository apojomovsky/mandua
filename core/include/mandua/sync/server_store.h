#pragma once

#include <filesystem>
#include <memory>

#include "mandua/sync/identity.h"
#include "mandua/sync/remote.h"

namespace mandua::sync {

/** @brief The server's SQLite storage. Safe to call from several threads. */
class ServerStore : public Remote {
 public:
  /** @brief Opens or creates a database.
   * @param database File to use.
   * @throws std::runtime_error if it cannot be opened.
   */
  explicit ServerStore(const std::filesystem::path& database);

  /** @brief Closes the database. */
  ~ServerStore() override;

  /** @brief Gets the server's identity, making it the first time.
   * @return Identity, the same from then on.
   * @throws std::runtime_error if it cannot be made or kept.
   */
  [[nodiscard]] Identity GetIdentity();

  /** @brief Who presents a secret. */
  enum class Guest {
    /** @brief Nobody known. */
    kNobody,
    /** @brief Somebody who may join, and see the locked vault. */
    kInvited,
    /** @brief A device that came before version 0.1.1, and may only join. */
    kOutdated,
    /** @brief A device. */
    kDevice,
    /** @brief A device that was removed. */
    kRemoved,
  };

  /** @brief Who presents a secret, and why it is refused if so. */
  struct Known {
    /** @brief Who. */
    Guest guest = Guest::kNobody;
    /** @brief Change of key that removed it, for kRemoved. */
    std::string change = {};
  };

  /** @brief Finds out who presents a secret.
   * @param secret Credential or invitation.
   * @return Who it is.
   */
  [[nodiscard]] Known Recognize(std::string_view secret);

  /** @brief Lets a device in with an invitation, which then is used up. The
   * same device may repeat it, as it may have missed the answer.
   * @param invitation Invitation.
   * @param membership What somebody with the passphrase signed for it.
   * @param credential Secret that it will present.
   * @return Nothing if the invitation is of no use; false if that device was
   * removed.
   * @throws std::invalid_argument if the membership is not good; the invitation
   * stays as it was.
   */
  std::optional<bool> Redeem(std::string_view invitation,
                             std::string_view membership,
                             std::string_view credential);

  std::optional<VaultRecord> Vault() override;
  bool CreateVault(const VaultRecord& vault) override;
  std::string Challenge() override;
  bool SetJoining(std::string_view joining, std::string_view proof) override;
  std::vector<std::string> Changes() override;
  bool PutChange(std::string_view change, bool all) override;
  std::vector<std::string> Members() override;
  bool Join(std::string_view membership, std::string_view credential) override;
  void Invite(std::string_view invitation) override;
  std::vector<RemoteObject> List() override;
  std::optional<Blob> Get(std::string_view id) override;
  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override;
  std::optional<std::int64_t> ShowAgain(std::string_view id,
                                        std::int64_t base) override;
  std::optional<std::vector<RemoteObject>> ListRecords() override;
  std::optional<Blob> GetRecord(std::string_view id) override;
  std::optional<std::int64_t> PutRecord(std::string_view id, std::int64_t base,
                                        std::string_view data) override;

  /** @brief Gets the relays that somebody chose.
   * @return Nothing if nobody did; empty to synchronize only at home.
   */
  std::optional<std::vector<std::string>> Relays();

  /** @brief Keeps the relays to use.
   * @param relays Addresses.
   * @throws std::invalid_argument if they are not good.
   */
  void KeepRelays(const std::vector<std::string>& relays);

 private:
  /** @brief Database connection and its lock. */
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua::sync
