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

  std::optional<VaultRecord> Vault() override;
  bool CreateVault(const VaultRecord& vault) override;
  std::vector<RemoteObject> List() override;
  std::optional<Blob> Get(std::string_view id) override;
  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override;
  std::optional<std::vector<RemoteObject>> ListRecords() override;
  std::optional<Blob> GetRecord(std::string_view id) override;
  std::optional<std::int64_t> PutRecord(std::string_view id, std::int64_t base,
                                        std::string_view data) override;

 private:
  /** @brief Database connection and its lock. */
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mandua::sync
