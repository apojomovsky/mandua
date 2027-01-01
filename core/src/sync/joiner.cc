#include "mandua/sync/joiner.h"

#include <mutex>
#include <stdexcept>
#include <utility>

#include "mandua/language.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"

#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/membership.h"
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
  // A vault that this one created, and its passphrase, if joining it failed.
  std::optional<NewVault> created;
  std::string passphrase;
  // Secret half of the lock. It is not kept anywhere.
  std::string lock_secret;
  // Cancelling comes from another thread, and may come first.
  std::mutex mutex;
  bool cancelled = false;
  // Whether it asked to be let in, which uses the invitation up.
  bool asked = false;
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

// Presents a membership. False if that device was removed.
bool Joiner::Present(const std::string& membership,
                     const std::string& credential) {
  impl_->asked = true;
  if (!impl_->invited->Join(membership, credential)) return false;
  impl_->key.membership = membership;
  impl_->server.token = credential;
  impl_->server.last_change.clear();
  std::shared_ptr<Remote> joined = Connect(impl_->server);
  const std::lock_guard lock(impl_->mutex);
  if (impl_->cancelled) joined->Cancel();
  impl_->joined = std::move(joined);
  return true;
}

// After it was let in, also if the answer was lost, the invitation opens
// nothing, and what this device was given does.
void Joiner::KeepAccess() {
  if (!impl_->asked) return;
  auto remote = impl_->joined;
  if (!remote) {
    try {
      static_cast<void>(impl_->invited->Vault());
      return;
    } catch (const Refused&) {
      auto server = impl_->server;
      server.token = impl_->credential;
      remote = Connect(server);
      static_cast<void>(remote->Vault());
    }
  }
  const std::lock_guard lock(impl_->mutex);
  if (impl_->cancelled) remote->Cancel();
  impl_->invited = std::move(remote);
}

// Lets this device in, as somebody who gave the passphrase.
void Joiner::LetIn() {
  if (impl_->joined) return;
  const auto joining = JoiningKey(impl_->lock_secret);
  if (impl_->invited->Vault().value().joining.empty()) {
    const auto challenge =
        EarlierOpenWith(impl_->lock_secret, impl_->invited->Challenge());
    if (challenge) {
      impl_->invited->SetJoining(joining.public_key,
                                 Hash(joining.public_key, *challenge));
    }
  }
  const auto renew = [this] {
    impl_->seed = RandomBytes(32);
    impl_->self = FromSeed(impl_->seed);
  };
  const auto present = [&] {
    return Present(MakeMembership(joining, impl_->key.vault_id, *impl_->self,
                                  impl_->credential),
                   impl_->credential);
  };
  if (!impl_->self) {
    if (LoadConfig(impl_->root)) {
      impl_->self = FindSelf(State(impl_->root), impl_->key.vault_id);
    }
    if (!impl_->self) renew();
  }
  if (present()) return;
  // That one was removed.
  renew();
  if (!present()) {
    throw std::runtime_error(
        Tr("Your always-on device is busy; try again in a while"));
  }
}

// If the last change brought no key, whoever made it is taken out, and those
// that stay get a good one. They also get another if that one was sealed with
// X25519 alone, as version 0.1.1 did.
void Joiner::Repair() {
  constexpr int attempts = 5;
  for (int attempt = 0; attempt < attempts; ++attempt) {
    if (impl_->key.later.empty()) return;
    const bool missing = impl_->key.later.back().empty();
    if (!missing && !EndsEarlier(impl_->key)) return;
    const auto facts = ReadChange(impl_->key.vault_id, impl_->key.joining,
                                  LastChange(impl_->key));
    const auto culprit = missing && facts ? facts->by : std::string();
    const auto joining = JoiningKey(impl_->lock_secret);
    const auto removed = RemovedFrom(impl_->key);
    std::vector<std::string> staying;
    for (const auto& text : impl_->joined->Members()) {
      const auto member =
          ReadMembership(impl_->key.joining, impl_->key.vault_id, text);
      if (member && member->id != culprit && !removed.contains(member->id)) {
        staying.push_back(text);
      }
    }
    const auto change = MakeChange(impl_->key, joining, staying, culprit);
    if (impl_->joined->PutChange(change, true)) {
      impl_->key = TakeChange(impl_->key, change, impl_->lock_secret);
      return;
    }
    for (const auto changes = impl_->joined->Changes();
         impl_->key.changes.size() < changes.size();) {
      impl_->key = TakeChange(impl_->key, changes[impl_->key.changes.size()],
                              impl_->lock_secret);
    }
  }
  throw std::runtime_error(
      Tr("Your always-on device is busy; try again in a while"));
}

bool Joiner::Enter() {
  const auto before = LoadConfig(impl_->root);
  const auto vault = impl_->invited->Vault();
  // It is compared with what a passphrase gave here: the server could say
  // another.
  if (!before || !vault || before->key.vault_id != vault->id ||
      !IsCurrent(before->key) || before->key.membership.empty() ||
      before->key.joining != vault->joining ||
      impl_->invited->Changes() != before->key.changes) {
    return false;
  }
  impl_->key = before->key;
  return Present(before->key.membership, before->server.token);
}

void Joiner::EnterWith(const Admission& admission) {
  impl_->key = admission.key;
  impl_->seed = admission.seed;
  if (!Present(admission.key.membership, admission.credential)) {
    throw std::runtime_error(
        Tr("Your always-on device is busy; try again in a while"));
  }
}

bool Joiner::Combines() {
  return impl_->joined && HoldsFiles(impl_->root) &&
         !impl_->joined->List().empty();
}

void Joiner::Unlock(std::string_view secret) {
  KeepAccess();
  auto key = UnlockVault(*impl_->invited, secret, impl_->server.last_change,
                         &impl_->lock_secret);
  key.membership = impl_->key.membership;
  impl_->key = std::move(key);
  LetIn();
  Repair();
}

std::string Joiner::Create(std::string_view passphrase, KdfCost cost) {
  if (!impl_->created) {
    impl_->created =
        CreateVault(*impl_->invited, passphrase, cost, &impl_->lock_secret);
    impl_->passphrase = passphrase;
    impl_->key = impl_->created->key;
  } else if (impl_->passphrase != passphrase) {
    throw std::runtime_error(
        Tr("Your always-on device has the passphrase that you gave before. "
           "Enter that one"));
  }
  KeepAccess();
  LetIn();
  return impl_->created->recovery_key;
}

ServerAccess Joiner::Access() const {
  return impl_->server;
}

void Joiner::Save() {
  SaveConfig(impl_->root, {impl_->server, impl_->key});
  State state(impl_->root);
  for (const char* before : {kRemovedSetting, kForgottenSetting}) {
    if (state.Setting(before)) state.Set(before, "");
  }
  if (!impl_->seed.empty()) {
    KeepSelf(state, impl_->key.vault_id, impl_->seed);
    impl_->seed.clear();
  }
  try {
    // From now on whoever removes a device gives this one the new key.
    CheckIn(impl_->root, *impl_->joined, impl_->key);
    LearnTheWay(impl_->root, *impl_->joined);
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
  auto access = AsOthersReach(root, config->server);
  access.token = invitation;
  access.away = remote->WhereAway().value_or(Away{});
  access.last_change = ChangeHash(LastChange(config->key));
  return ConnectionCode(access);
}

std::optional<ServerAccess> NeedsPassphrase(const std::filesystem::path& root) {
  const auto config = LoadConfig(root);
  if (!config || IsCurrent(config->key)) return std::nullopt;
  auto access = config->server;
  // So that the server cannot hide a removal that this device knows.
  if (!config->key.lock.empty()) {
    access.last_change = ChangeHash(LastChange(config->key));
  }
  return access;
}

bool WasRemoved(const std::filesystem::path& root) {
  try {
    return LoadConfig(root) && State(root).Setting(kRemovedSetting) == "1";
  } catch (const std::exception&) {
    return false;
  }
}

bool WasForgotten(const std::filesystem::path& root) {
  try {
    return LoadConfig(root) && State(root).Setting(kForgottenSetting) == "1";
  } catch (const std::exception&) {
    return false;
  }
}

bool MustConnect(const std::filesystem::path& root) {
  try {
    return !LoadConfig(root) || NeedsPassphrase(root) || WasRemoved(root) ||
           WasForgotten(root);
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace mandua::sync
