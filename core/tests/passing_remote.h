#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/sync/remote.h"

/** @brief Passes everything on to another one, for tests that change a part. */
class PassingRemote : public mandua::sync::Remote {
 public:
  /** @brief Stands before a server.
   * @param remote The server.
   */
  explicit PassingRemote(mandua::sync::Remote& remote) : remote_(remote) {}

  std::optional<mandua::sync::VaultRecord> Vault() override {
    return remote_.Vault();
  }
  bool CreateVault(const mandua::sync::VaultRecord& vault) override {
    return remote_.CreateVault(vault);
  }
  std::string Challenge() override { return remote_.Challenge(); }
  bool SetJoining(std::string_view joining, std::string_view proof) override {
    return remote_.SetJoining(joining, proof);
  }
  std::vector<std::string> Changes() override { return remote_.Changes(); }
  bool PutChange(std::string_view change, bool all) override {
    return remote_.PutChange(change, all);
  }
  std::vector<std::string> Members() override { return remote_.Members(); }
  bool Join(std::string_view membership, std::string_view credential) override {
    return remote_.Join(membership, credential);
  }
  void Invite(std::string_view invitation) override {
    remote_.Invite(invitation);
  }
  std::vector<mandua::sync::RemoteObject> List() override {
    return remote_.List();
  }
  std::optional<mandua::sync::Blob> Get(std::string_view id) override {
    return remote_.Get(id);
  }
  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override {
    return remote_.Put(id, base, data);
  }
  std::optional<std::int64_t> ShowAgain(std::string_view id,
                                        std::int64_t base) override {
    return remote_.ShowAgain(id, base);
  }
  std::optional<std::vector<mandua::sync::RemoteObject>> ListRecords()
      override {
    return remote_.ListRecords();
  }
  std::optional<mandua::sync::Blob> GetRecord(std::string_view id) override {
    return remote_.GetRecord(id);
  }
  std::optional<std::int64_t> PutRecord(std::string_view id, std::int64_t base,
                                        std::string_view data) override {
    return remote_.PutRecord(id, base, data);
  }

 protected:
  /** @brief The server. */
  mandua::sync::Remote& remote_;
};
