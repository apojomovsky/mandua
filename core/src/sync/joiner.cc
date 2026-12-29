#include "mandua/sync/joiner.h"

#include <mutex>
#include <stdexcept>
#include <utility>

#include "mandua/language.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"

#include "sync/crypto.h"
#include "sync/self.h"
#include "sync/state.h"

namespace mandua::sync {
namespace {

constexpr std::size_t kCredentialBytes = 32;

}  // namespace

struct Joiner::Impl {
  std::filesystem::path root;
  ServerAccess server;
  // With the invitation, and then with the credential.
  std::shared_ptr<Remote> invited;
  std::shared_ptr<Remote> joined;
  std::optional<Self> self;
  // Seed of an identity that is new; empty if the folder has it already.
  std::string seed;
  const std::string credential = Hex(RandomBytes(kCredentialBytes));
  VaultKey key;
  // Cancelling comes from another thread, and may come first.
  std::mutex mutex;
  bool cancelled = false;
};

Joiner::Joiner(std::filesystem::path root, ServerAccess server)
    : impl_(new Impl) {
  impl_->root = std::move(root);
  impl_->invited = Connect(server);
  impl_->server = std::move(server);
}

Joiner::~Joiner() = default;

void Joiner::Cancel() {
  const std::lock_guard lock(impl_->mutex);
  impl_->cancelled = true;
  impl_->invited->Cancel();
  if (impl_->joined) impl_->joined->Cancel();
}

bool Joiner::HasVault() {
  return impl_->invited->Vault().has_value();
}

// The credential has the identifier of the identity that signs, so that
// removing the one that others see removes the other.
void Joiner::Join(std::string_view vault_id) {
  if (impl_->joined) return;
  const auto renew = [this] {
    impl_->seed = RandomBytes(32);
    impl_->self = FromSeed(impl_->seed);
  };
  if (!impl_->self) {
    if (!vault_id.empty() && LoadConfig(impl_->root)) {
      impl_->self = FindSelf(State(impl_->root), vault_id);
    }
    if (!impl_->self) renew();
  }
  if (!impl_->invited->Join(impl_->self->id, impl_->credential)) {
    // That one was removed.
    renew();
    if (!impl_->invited->Join(impl_->self->id, impl_->credential)) {
      throw std::runtime_error(Tr("The server is busy; try again"));
    }
  }
  impl_->server.token = impl_->credential;
  impl_->server.last_change.clear();
  std::shared_ptr<Remote> joined = Connect(impl_->server);
  const std::lock_guard lock(impl_->mutex);
  if (impl_->cancelled) joined->Cancel();
  impl_->joined = std::move(joined);
}

bool Joiner::Enter() {
  const auto before = LoadConfig(impl_->root);
  const auto vault = impl_->invited->Vault();
  // The lock is compared with the one that a passphrase opened here: the server
  // could give another.
  if (!before || !vault || before->key.vault_id != vault->id ||
      before->key.lock.empty() || before->key.lock != vault->lock ||
      impl_->invited->Changes() != before->key.changes) {
    return false;
  }
  Join(vault->id);
  impl_->key = before->key;
  return true;
}

bool Joiner::Combines() {
  return impl_->joined && HoldsFiles(impl_->root) &&
         !impl_->joined->List().empty();
}

std::string Joiner::Unlock(std::string_view secret, KdfCost cost) {
  auto key = UnlockVault(*impl_->invited, secret, impl_->server.last_change);
  std::string recovery;
  Join(key.vault_id);
  if (key.lock.empty()) {
    auto renewed = RenewVault(*impl_->joined, key, secret, cost);
    key = std::move(renewed.key);
    recovery = std::move(renewed.recovery_key);
  }
  impl_->key = std::move(key);
  return recovery;
}

std::string Joiner::Create(std::string_view passphrase, KdfCost cost) {
  Join({});
  auto created = CreateVault(*impl_->joined, passphrase, cost);
  impl_->key = std::move(created.key);
  return std::move(created.recovery_key);
}

void Joiner::Save() {
  SaveConfig(impl_->root, {impl_->server, impl_->key});
  if (!impl_->seed.empty()) {
    State state(impl_->root);
    KeepSelf(state, impl_->key.vault_id, impl_->seed);
    impl_->seed.clear();
  }
  try {
    // From now on whoever removes a device gives this one the new key.
    CheckIn(impl_->root, *impl_->joined, impl_->key);
  } catch (const std::exception&) {
    // Synchronizing does it too.
  }
}

std::string InviteDevice(const std::filesystem::path& root) {
  auto config = LoadConfig(root);
  if (!config) {
    throw std::runtime_error(
        Tr("Connect an always-on device first, to have one to share"));
  }
  if (config->server.fingerprint.empty()) {
    throw std::runtime_error(
        Tr("This folder was set up without a code. Give the other device the "
           "same address and token"));
  }
  const auto remote = Connect(config->server);
  CatchUp(root, *remote, config->key);
  const auto invitation = NewInvitation();
  remote->Invite(invitation);
  auto access = config->server;
  access.token = invitation;
  access.last_change = ChangeHash(LastChange(config->key));
  return ConnectionCode(access);
}

}  // namespace mandua::sync
