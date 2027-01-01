#include "mandua/sync/phone_connection.h"

#include <algorithm>
#include <exception>
#include <optional>
#include <stdexcept>
#include <utility>

#include "mandua/language.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/pairing.h"
#include "mandua/sync/sync.h"

namespace mandua::sync {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kBetweenLooks = std::chrono::milliseconds(150);

}  // namespace

struct PhoneConnection::Work {
  std::unique_ptr<HomeServer> server;
  std::unique_ptr<Joiner> joiner;
  std::unique_ptr<Doorkeeper> doorkeeper;
  std::unique_ptr<PairingHost> host;
  // When codes stop to follow each other.
  Clock::time_point until;
  Clock::time_point let_in;
};

PhoneConnection::PhoneConnection(std::filesystem::path root,
                                 std::function<void()> changed, KdfCost cost,
                                 PhoneTiming timing, bool anew, Kind kind)
    : root_(std::move(root)),
      changed_(std::move(changed)),
      cost_(cost),
      timing_(timing),
      anew_(anew),
      work_(std::make_unique<Work>()) {
  state_.kind = kind;
  state_.typing = kind == Kind::kComputer;
  try {
    if (!anew_ && LoadConfig(root_)) {
      state_.step = PhoneStep::kUnlock;
      state_.configured = true;
    }
  } catch (const std::exception& error) {
    state_.error = error.what();
  }
  worker_ = std::thread([this] {
    Loop();
  });
}

PhoneConnection::~PhoneConnection() {
  {
    const std::lock_guard lock(mutex_);
    leaving_ = true;
  }
  wake_.notify_all();
  worker_.join();
}

PhoneState PhoneConnection::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
}

void PhoneConnection::Fail(std::string reason) {
  const std::lock_guard lock(mutex_);
  state_.error = std::move(reason);
}

void PhoneConnection::Run(PhoneStep step, bool may_leave,
                          std::function<void(PhoneState&)> task) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy || state_.step != step) return;
    state_.busy = true;
    state_.may_leave = may_leave;
    state_.error.clear();
    task_ = std::move(task);
    asked_ = step;
  }
  wake_.notify_all();
}

// Does what is asked, and meanwhile looks at how the phone is doing.
void PhoneConnection::Loop() {
  std::unique_lock lock(mutex_);
  while (true) {
    wake_.wait_for(lock, kBetweenLooks, [this] {
      return leaving_ || task_;
    });
    // One that was asked for is done, as a vault that may be created.
    if (leaving_ && !task_) return;
    const auto task = std::exchange(task_, {});
    if (task && state_.step != asked_) {
      // It went on by itself just before.
      state_.busy = false;
      continue;
    }
    const PhoneState before = state_;
    PhoneState next = before;
    lock.unlock();
    bool told = task != nullptr;
    try {
      if (task) {
        next.may_leave = true;
        task(next);
      } else {
        told = Look(next);
      }
    } catch (const std::exception& error) {
      next = before;
      next.may_leave = before.recovery_key.empty();
      next.error = error.what();
      told = true;
    }
    next.busy = false;
    lock.lock();
    if (!told) continue;
    // What was asked for meanwhile comes now.
    next.busy = task_ != nullptr;
    state_ = std::move(next);
    lock.unlock();
    if (changed_) changed_();
    lock.lock();
  }
}

// Returns whether something is another.
bool PhoneConnection::Look(PhoneState& next) {
  if (!work_->host ||
      (next.step != PhoneStep::kCode && next.step != PhoneStep::kNumber)) {
    return false;
  }
  switch (work_->host->Now()) {
    case PairingHost::State::kWaiting:
      return false;
    case PairingHost::State::kAsking: {
      if (next.step == PhoneStep::kNumber) return false;
      const auto guest = work_->host->Guest();
      if (!guest) return false;
      next.step = PhoneStep::kNumber;
      next.phone = guest->name.empty() ? Tr("A device") : guest->name;
      next.link.clear();
      next.code.clear();
      next.error.clear();
      return true;
    }
    case PairingHost::State::kLetIn:
      if (Clock::now() - work_->let_in < timing_.taking) return false;
      next.phone.clear();
      Offer(next);
      next.error =
          next.kind == Kind::kComputer
              ? Tr("The other computer went away before it was connected. Here "
                   "is a new code, to begin again")
              : Tr("The phone went away before it was connected. Here is a "
                   "new code, to begin again");
      return true;
    case PairingHost::State::kDone:
      next.step = PhoneStep::kDone;
      return true;
    case PairingHost::State::kCancelled:
      next.step = PhoneStep::kCode;
      next.phone.clear();
      Offer(next);
      next.error =
          Tr("That was not the number, three times. Here is a new "
             "code, to begin again");
      return true;
    case PairingHost::State::kExpired:
      if (next.link.empty()) return false;
      if (!next.typing && Clock::now() < work_->until) {
        Offer(next);
      } else {
        next.link.clear();
        next.code.clear();
      }
      return true;
  }
  return false;
}

void PhoneConnection::Offer(PhoneState& next) {
  if (!work_->host) {
    const auto address = AddressHere();
    if (address.empty() || address.starts_with("127.")) {
      throw std::runtime_error(
          next.kind == Kind::kComputer
              ? Tr("This computer is not in a local network. Connect it to the "
                   "same Wi-Fi as the other one")
              : Tr("This computer is not in a local network. Connect it to the "
                   "same Wi-Fi as your phone"));
    }
    work_->host = std::make_unique<PairingHost>(address);
  }
  const auto code =
      work_->host->Offer(next.typing ? timing_.whole : timing_.scanned);
  next.link = PairingLink(code);
  next.code = WritePairingCode(code);
  next.step = PhoneStep::kCode;
}

void PhoneConnection::Create(std::string passphrase) {
  if (State().step != PhoneStep::kCreate) return;
  Run(PhoneStep::kCreate, /*may_leave=*/false,
      [this, passphrase = std::move(passphrase)](PhoneState& next) {
        if (!work_->server) {
          work_->server = HomeServer::Create(root_, anew_);
        }
        if (!work_->joiner) {
          work_->joiner =
              std::make_unique<Joiner>(root_, work_->server->Invite());
        }
        // An earlier try may have got so far without this folder knowing.
        if (work_->joiner->HasVault() && next.recovery_key.empty()) {
          work_->joiner->Unlock(passphrase);
          work_->joiner->Save();
          next.configured = true;
          work_->doorkeeper = std::make_unique<Doorkeeper>(root_, passphrase);
          work_->until = Clock::now() + timing_.whole;
          Offer(next);
          return;
        }
        next.recovery_key = work_->joiner->Create(passphrase, cost_);
        next.step = PhoneStep::kRecovery;
        // Shown whatever happens next, as nothing else can recover it.
        next.may_leave = false;
        try {
          work_->joiner->Save();
          next.configured = true;
          work_->doorkeeper = std::make_unique<Doorkeeper>(root_, passphrase);
        } catch (const std::exception& error) {
          next.error = error.what();
        }
      });
}

void PhoneConnection::ConfirmSaved() {
  Run(PhoneStep::kRecovery, /*may_leave=*/true, [this](PhoneState& next) {
    next.recovery_key.clear();
    if (!next.configured) {
      work_->joiner->Save();
      next.configured = true;
    }
    if (!work_->doorkeeper) {
      next.step = PhoneStep::kUnlock;
      return;
    }
    next.step = PhoneStep::kCode;
    work_->until = Clock::now() + timing_.whole;
    try {
      Offer(next);
    } catch (const std::exception& error) {
      next.error = error.what();
    }
  });
}

void PhoneConnection::Unlock(std::string secret) {
  Run(PhoneStep::kUnlock, /*may_leave=*/true,
      [this, secret = std::move(secret)](PhoneState& next) {
        // No program may be serving the notes now.
        if (!work_->server) work_->server = HomeServer::Resume(root_);
        work_->doorkeeper = std::make_unique<Doorkeeper>(root_, secret);
        next.step = PhoneStep::kCode;
        work_->until = Clock::now() + timing_.whole;
        try {
          Offer(next);
        } catch (const std::exception& error) {
          next.error = error.what();
        }
      });
}

void PhoneConnection::Renew(bool typing) {
  Run(PhoneStep::kCode, /*may_leave=*/true, [this, typing](PhoneState& next) {
    next.typing = typing || next.kind == Kind::kComputer;
    work_->until = Clock::now() + timing_.whole;
    Offer(next);
  });
}

void PhoneConnection::Enter(std::string number) {
  std::erase_if(number, [](char c) {
    return c == ' ';
  });
  Run(PhoneStep::kNumber, /*may_leave=*/true,
      [this, number = std::move(number)](PhoneState& next) {
        const bool right =
            work_->host->Enter(number, [this](const PairingGuest& guest) {
              return work_->doorkeeper->Admit(guest);
            });
        work_->let_in = Clock::now();
        if (!right) {
          next.error =
              next.kind == Kind::kComputer
                  ? Tr("That is not the number that the other computer shows")
                  : Tr("That is not the number that the phone shows");
        }
      });
}

namespace {

// What is another if it is a computer.
std::optional<StepText> TextOfComputer(const PhoneState& state) {
  switch (state.step) {
    case PhoneStep::kCode:
      if (state.link.empty()) {
        return StepText{Tr("Connect the other computer"),
                        Tr("There is no code now, as the last one was not used "
                           "in time.")};
      }
      return StepText{
          Tr("Type this code on the other computer"),
          Tr("There, open Mandu'a and choose Devices, I Have a Code. Both have "
             "to be on the same Wi-Fi.")};
    case PhoneStep::kNumber:
      return StepText{Tr("Type the number that the other computer shows"),
                      Tr("{0} wants to connect. If your other computer shows "
                         "no number, it is not yours that asks: cancel.",
                         state.phone)};
    case PhoneStep::kDone:
      return StepText{
          Tr("Your computers are connected"),
          Tr("Your notes are going to the other one now. Changes pass between "
             "both while this computer is on and Mandu'a is running.")};
    case PhoneStep::kCreate:
    case PhoneStep::kRecovery:
    case PhoneStep::kUnlock:
      break;
  }
  return std::nullopt;
}

}  // namespace

StepText TextOf(const PhoneState& state) {
  if (state.kind == Kind::kComputer) {
    if (auto text = TextOfComputer(state)) return *std::move(text);
  }
  switch (state.step) {
    case PhoneStep::kCreate:
      return {Tr("Choose a passphrase"),
              Tr("A few words that you will remember. Your computer asks for "
                 "them when you add a device.")};
    case PhoneStep::kRecovery:
      return {Tr("Save your recovery sheet"),
              Tr("If you forget the passphrase, only this page helps. Print "
                 "it, and keep it away from your devices.")};
    case PhoneStep::kUnlock:
      return {Tr("Enter your passphrase"),
              Tr("So that only you can add a device. It stays on this "
                 "computer.")};
    case PhoneStep::kCode:
      if (state.link.empty()) {
        return {Tr("Connect your phone"),
                Tr("There is no code now, as the last one was not used in "
                   "time.")};
      }
      if (state.typing) {
        return {Tr("Type this code on the phone"),
                Tr("There, open Mandu'a and choose Settings, Devices, I Have a "
                   "Code. Both have to be on the same Wi-Fi.")};
      }
      return {Tr("Point the camera of your phone here"),
              Tr("Then touch the link that appears. Both have to be on the "
                 "same Wi-Fi.")};
    case PhoneStep::kNumber:
      return {Tr("Type the number that the phone shows"),
              Tr("{0} wants to connect. If your phone shows no number, it is "
                 "not yours that asks: cancel.",
                 state.phone)};
    case PhoneStep::kDone:
      break;
  }
  return {Tr("Your phone is connected"),
          Tr("Your notes are going to it now. Changes pass between both while "
             "this computer is on and Mandu'a is running.")};
}

}  // namespace mandua::sync
