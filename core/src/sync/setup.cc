#include "mandua/sync/setup.h"

#include <exception>
#include <stdexcept>
#include <utility>

#include "mandua/language.h"
#include "mandua/settings.h"
#include "mandua/sync/http.h"

namespace mandua::sync {

Setup::Setup(std::filesystem::path root, std::function<void()> changed,
             KdfCost cost)
    : root_(std::move(root)), changed_(std::move(changed)), cost_(cost) {}

Setup::~Setup() {
  // Creating a vault goes on, as the server may already have it.
  if (remote_ && State().may_leave) remote_->Cancel();
  if (worker_.joinable()) worker_.join();
}

SetupState Setup::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
}

bool Setup::At(SetupStep step) const {
  const std::lock_guard lock(mutex_);
  return !state_.busy && state_.step == step;
}

void Setup::Fail(std::string reason) {
  const std::lock_guard lock(mutex_);
  state_.error = std::move(reason);
}

void Setup::Join(std::string_view code) {
  if (!At(SetupStep::kServer)) return;
  try {
    Start(ParseConnectionCode(code));
  } catch (const std::exception& error) {
    Fail(error.what());
  }
}

void Setup::Connect(const ServerAccess& server) {
  if (!At(SetupStep::kServer)) return;
  try {
    Start(server);
  } catch (const std::exception& error) {
    Fail(error.what());
  }
}

void Setup::Start(ServerAccess server) {
  remote_ = sync::Connect(server);
  config_.server = std::move(server);
  Run([this](SetupState& next) {
    const auto vault = remote_->Vault();
    if (!vault) {
      next.step = SetupStep::kCreate;
      return;
    }
    const auto before = LoadConfig(root_);
    if (before && before->key.vault_id == vault->id) {
      // Only the address or the code changed.
      Save(before->key);
      next.step = SetupStep::kDone;
      next.configured = true;
      return;
    }
    next.combines = HoldsFiles(root_) && !remote_->List().empty();
    next.step = SetupStep::kUnlock;
  });
}

void Setup::Unlock(std::string secret) {
  if (!At(SetupStep::kUnlock)) return;
  Run([this, secret = std::move(secret)](SetupState& next) {
    Save(UnlockVault(*remote_, secret));
    next.step = SetupStep::kDone;
    next.configured = true;
  });
}

void Setup::Create(std::string passphrase, std::string_view repeated) {
  if (!At(SetupStep::kCreate)) return;
  if (passphrase != repeated) return Fail(Tr("The passphrases differ"));
  Run(
      [this, passphrase = std::move(passphrase)](SetupState& next) {
        const auto created = CreateVault(*remote_, passphrase, cost_);
        // Shown whatever happens next, as nothing else can recover it.
        next.recovery_key = created.recovery_key;
        next.step = SetupStep::kRecovery;
        next.may_leave = false;
        config_.key = created.key;
        try {
          Save(created.key);
          next.configured = true;
        } catch (const std::exception& error) {
          next.error = error.what();
        }
      },
      /*may_leave=*/false);
}

void Setup::ConfirmSaved() {
  if (!At(SetupStep::kRecovery)) return;
  try {
    // Unless that failed before.
    if (!State().configured) Save(config_.key);
    const std::lock_guard lock(mutex_);
    state_ = {};
    state_.step = SetupStep::kDone;
    state_.configured = true;
  } catch (const std::exception& error) {
    // The key is safe, so this can be given up.
    const std::lock_guard lock(mutex_);
    state_.error = error.what();
    state_.may_leave = true;
  }
}

void Setup::Save(const VaultKey& key) {
  config_.key = key;
  SaveConfig(root_, config_);
}

void Setup::Run(std::function<void(SetupState&)> work, bool may_leave) {
  if (worker_.joinable()) worker_.join();
  SetupState next;
  {
    const std::lock_guard lock(mutex_);
    state_.error.clear();
    next = state_;
    state_.busy = true;
    state_.may_leave = may_leave;
  }
  worker_ = std::thread([this, work = std::move(work), next]() mutable {
    const SetupState before = next;
    try {
      work(next);
    } catch (const Unreachable& error) {
      next = before;
      next.error = Tr("{0}. Is it running, and is this device on its network?",
                      error.what());
    } catch (const std::exception& error) {
      next = before;
      next.error = error.what();
    }
    {
      const std::lock_guard lock(mutex_);
      state_ = std::move(next);
    }
    if (changed_) changed_();
  });
}

StepText TextOf(const SetupState& state) {
  switch (state.step) {
    case SetupStep::kServer:
      return {
          Tr("Connect your always-on device"),
          Tr("An always-on device, such as a small computer at home, keeps an "
             "encrypted copy that it cannot read, and passes changes between "
             "your devices. Paste the connection code that installing it "
             "printed, or that another device shows in Add Another Device.")};
    case SetupStep::kUnlock:
      return {
          Tr("Unlock your notes"),
          Tr("Your always-on device already holds notes. Enter their "
             "passphrase to add this device.") +
              (state.combines
                   ? ' ' + Tr("This device and your others both have files: "
                              "they will be combined, and nothing is deleted.")
                   : "")};
    case SetupStep::kCreate:
      return {Tr("Choose a passphrase"),
              Tr("Your always-on device is new. The passphrase encrypts your "
                 "notes, and it never learns it. Your other devices will ask "
                 "for it.")};
    case SetupStep::kRecovery:
      return {Tr("Save your recovery key"),
              Tr("It unlocks your notes if you forget the passphrase. It is "
                 "shown only now, so keep it somewhere safe.")};
    case SetupStep::kDone:
      break;
  }
  return {Tr("First synchronization"),
          Tr("This device is connected. From now on it synchronizes by itself, "
             "and you can go on working meanwhile.")};
}

std::string DeviceCode(const std::filesystem::path& root) {
  const auto config = LoadConfig(root);
  if (!config) {
    throw std::runtime_error(
        Tr("Connect an always-on device first, to have one to share"));
  }
  if (config->server.fingerprint.empty()) {
    throw std::runtime_error(
        Tr("This folder was set up without a code. Give the other device the "
           "same address and token"));
  }
  return ConnectionCode(config->server);
}

bool OffersSetup(const std::filesystem::path& root) {
  try {
    return !LoadSettings(root).started_fresh && !HoldsFiles(root) &&
           !LoadConfig(root);
  } catch (const std::exception&) {
    // Something is there, so it is not new.
    return false;
  }
}

}  // namespace mandua::sync
