#include "mandua/sync/setup.h"

#include <exception>
#include <stdexcept>
#include <utility>
#include <vector>

#include "mandua/language.h"
#include "mandua/settings.h"
#include "mandua/sync/away.h"
#include "mandua/sync/joiner.h"

namespace mandua::sync {
namespace {

constexpr const char* kCodeStart = "mandua://";

}  // namespace

Setup::Setup(std::filesystem::path root, std::function<void()> changed,
             KdfCost cost)
    : root_(std::move(root)), changed_(std::move(changed)), cost_(cost) {
  try {
    if (const auto access = NeedsPassphrase(root_)) {
      joiner_ = std::make_unique<Joiner>(root_, *access);
      state_.step = SetupStep::kUnlock;
      state_.again = true;
      state_.may_return = true;
    }
    state_.removed = WasRemoved(root_);
    state_.forgotten = WasForgotten(root_);
  } catch (const std::exception&) {
    // Whoever shows it reads the same, and tells it.
    state_ = {};
  }
}

Setup::~Setup() {
  // Creating a vault goes on, as the server may already have it.
  if (joiner_ && State().may_leave) joiner_->Cancel();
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
    const auto server = ParseConnectionCode(code);
    by_code_ = true;
    Start(server);
  } catch (const std::exception& error) {
    Fail(error.what());
  }
}

void Setup::Connect(const ServerAccess& server) {
  if (!At(SetupStep::kServer)) return;
  try {
    by_code_ = false;
    Start(server);
  } catch (const std::exception& error) {
    Fail(error.what());
  }
}

void Setup::Start(const ServerAccess& server) {
  wrong_ = 0;
  joiner_ = std::make_unique<Joiner>(root_, server);
  Run([this](SetupState& next) {
    if (!joiner_->HasVault()) {
      next.step = SetupStep::kCreate;
      return;
    }
    if (joiner_->Enter()) {
      joiner_->Save();
      next.step = Last();
      next.configured = true;
      return;
    }
    next.combines = HoldsFiles(root_);
    next.step = SetupStep::kUnlock;
    next.may_return = true;
  });
}

void Setup::Keep(SetupState& next, std::string recovery) {
  next.may_return = false;
  if (recovery.empty()) {
    joiner_->Save();
    next.step = Last();
    next.configured = true;
    return;
  }
  // Shown whatever happens next, as nothing else can recover it.
  next.recovery_key = std::move(recovery);
  next.step = SetupStep::kRecovery;
  next.may_leave = false;
  try {
    joiner_->Save();
    next.configured = true;
  } catch (const std::exception& error) {
    next.error = error.what();
  }
}

void Setup::Unlock(std::string secret) {
  if (!At(SetupStep::kUnlock)) return;
  // The code was pasted where the passphrase goes.
  if (secret.find(kCodeStart) != std::string::npos) {
    {
      const std::lock_guard lock(mutex_);
      state_.step = SetupStep::kServer;
      state_.again = false;
      state_.may_return = false;
    }
    return Join(secret);
  }
  Run(
      [this, secret = std::move(secret)](SetupState& next) {
        joiner_->Unlock(secret);
        Keep(next, {});
      },
      /*may_leave=*/false);
}

void Setup::Return() {
  const std::lock_guard lock(mutex_);
  if (state_.busy || !state_.may_return) return;
  const SetupState before = std::exchange(state_, {});
  state_.removed = before.removed;
  state_.forgotten = before.forgotten;
}

void Setup::Create(std::string passphrase, std::string_view repeated) {
  if (!At(SetupStep::kCreate)) return;
  if (passphrase != repeated) return Fail(Tr("The passphrases differ"));
  Run(
      [this, passphrase = std::move(passphrase)](SetupState& next) {
        Keep(next, joiner_->Create(passphrase, cost_));
      },
      /*may_leave=*/false);
}

void Setup::ConfirmSaved() {
  if (!At(SetupStep::kRecovery)) return;
  try {
    // Unless that failed before.
    if (!State().configured) joiner_->Save();
    const auto last = Last();
    const std::lock_guard lock(mutex_);
    state_ = {};
    state_.step = last;
    state_.configured = true;
  } catch (const std::exception& error) {
    // The key is safe, so this can be given up.
    const std::lock_guard lock(mutex_);
    state_.error = error.what();
    state_.may_leave = true;
  }
}

SetupStep Setup::Last() const {
  return AsksAboutAway(root_) ? SetupStep::kAway : SetupStep::kDone;
}

void Setup::Choose(bool relay) {
  if (!At(SetupStep::kAway)) return;
  Run([this, relay](SetupState& next) {
    ChooseAway(root_, relay ? PublicRelays() : std::vector<std::string>());
    next.step = SetupStep::kDone;
  });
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
    } catch (const WrongSecret& error) {
      next = before;
      next.error = error.what();
      if (++wrong_ > 1) {
        next.error += ". " + Tr("Check the capital letters. The recovery key "
                                "that you saved works here too");
      }
    } catch (const Refused& error) {
      next = before;
      next.error = by_code_
                       ? Tr("This code was used already, or is more than a day "
                            "old. Open Add Another Device on a device that is "
                            "connected, to get a new one")
                       : error.what();
      // Only a new code helps, also if this device was removed or forgotten
      // before the update.
      next.step = SetupStep::kServer;
      next.again = false;
      next.may_return = false;
    } catch (const Stranger& error) {
      next = before;
      next.error = error.what();
      next.step = SetupStep::kServer;
      next.again = false;
      next.may_return = false;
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
      if (state.removed) {
        return {Tr("Connect this device again"),
                Tr("It was removed from your devices, so nothing is sent or "
                   "received. Its notes are still here. To synchronize again, "
                   "open Add Another Device on one of the others, and paste "
                   "here the code that it shows.")};
      }
      if (state.forgotten) {
        return {Tr("Connect this device again"),
                Tr("Your always-on device does not know this one any more, or "
                   "is a new one. Your notes are still here. Open Add Another "
                   "Device on one that is connected, and paste here the code "
                   "that it shows.")};
      }
      return {
          Tr("Connect your always-on device"),
          Tr("An always-on device, such as a small computer at home, keeps an "
             "encrypted copy that it cannot read, and passes changes between "
             "your devices. Paste the connection code that installing it "
             "printed, or that another device shows in Add Another Device.")};
    case SetupStep::kUnlock:
      if (state.again) {
        return {Tr("Enter your passphrase once"),
                Tr("This version makes sure that only somebody who knows your "
                   "passphrase can add a device. Enter it here to go on "
                   "synchronizing. Your notes stay as they are.")};
      }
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
    case SetupStep::kAway: {
      std::string text;
      for (const auto& paragraph : AwayExplanation()) {
        text += (text.empty() ? "" : "\n\n") + paragraph;
      }
      return {Tr(kAwayQuestion), text};
    }
    case SetupStep::kDone:
      break;
  }
  return {Tr("First synchronization"),
          Tr("This device is connected. From now on it synchronizes by itself, "
             "and you can go on working meanwhile.")};
}

Invitation::Invitation(std::filesystem::path root,
                       std::function<void()> changed) {
  worker_ =
      std::thread([this, root = std::move(root), changed = std::move(changed)] {
        InvitationState next{false, {}, {}};
        try {
          next.code = InviteDevice(root);
        } catch (const std::exception& error) {
          next.error = error.what();
        }
        {
          const std::lock_guard lock(mutex_);
          state_ = std::move(next);
        }
        if (changed) changed();
      });
}

Invitation::~Invitation() {
  worker_.join();
}

InvitationState Invitation::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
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
