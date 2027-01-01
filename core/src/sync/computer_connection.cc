#include "mandua/sync/computer_connection.h"

#include <exception>
#include <optional>
#include <stdexcept>
#include <utility>

#include "mandua/language.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/pairing.h"
#include "mandua/sync/sync.h"

namespace mandua::sync {

struct ComputerConnection::Visit {
  PairingCode code;
  std::optional<PairingVisit> visit;
};

ComputerConnection::ComputerConnection(std::filesystem::path root,
                                       std::function<void()> changed,
                                       bool itself)
    : root_(std::move(root)), changed_(std::move(changed)), itself_(itself) {
  // One that was removed, or that needs its passphrase, may begin again.
  if (!MustConnect(root_) && DeviceJob(root_).ready()) {
    state_.step = ComputerStep::kTaken;
    state_.configured = true;
  }
}

ComputerConnection::~ComputerConnection() {
  {
    const std::lock_guard lock(mutex_);
    leaving_ = true;
    if (visit_ && visit_->visit) visit_->visit->Cancel();
  }
  if (worker_.joinable()) worker_.join();
}

ComputerState ComputerConnection::State() const {
  const std::lock_guard lock(mutex_);
  return state_;
}

void ComputerConnection::Tell(
    const std::function<void(ComputerState&)>& change) {
  {
    const std::lock_guard lock(mutex_);
    change(state_);
  }
  if (changed_) changed_();
}

void ComputerConnection::Take(std::string_view text) {
  const std::lock_guard lock(mutex_);
  if (state_.busy || (state_.step != ComputerStep::kCode &&
                      state_.step != ComputerStep::kConfirm)) {
    return;
  }
  state_.error.clear();
  try {
    auto code = ReadPairingCode(text);
    // Another app of this device could wait there for its notes.
    if (!itself_ && IsThisDevice(code.address)) {
      throw std::invalid_argument(
          Tr("This code leads back to this phone. Use the one that your "
             "computer shows"));
    }
    state_.step = ComputerStep::kConfirm;
    state_.address = code.address;
    visit_ = std::make_unique<Visit>();
    visit_->code = std::move(code);
  } catch (const std::exception& error) {
    state_.step = ComputerStep::kCode;
    state_.error = error.what();
  }
}

void ComputerConnection::Return() {
  const std::lock_guard lock(mutex_);
  if (state_.busy) return;
  if (state_.step == ComputerStep::kConfirm) state_ = {};
  if (state_.step == ComputerStep::kSend) {
    state_.step = ComputerStep::kConfirm;
    state_.error.clear();
  }
}

void ComputerConnection::Confirm(std::string name) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy || (state_.step != ComputerStep::kConfirm &&
                        state_.step != ComputerStep::kSend)) {
      return;
    }
    if (state_.step == ComputerStep::kConfirm && HoldsFiles(root_)) {
      state_.step = ComputerStep::kSend;
      state_.error.clear();
      return;
    }
    state_.busy = true;
    state_.error.clear();
    visit_->visit.emplace(visit_->code);
  }
  // The one before has ended, as nothing is busy.
  if (worker_.joinable()) worker_.join();
  worker_ = std::thread([this, name = std::move(name)] {
    Connect(name);
  });
}

void ComputerConnection::Connect(const std::string& name) {
  // Only this thread changes it while busy.
  auto& visit = *visit_->visit;
  try {
    auto number = visit.Ask(name);
    Tell([&number](ComputerState& state) {
      state.step = ComputerStep::kNumber;
      state.number = std::move(number);
    });
    const auto joiner = visit.Enter(root_);
    {
      const std::lock_guard lock(mutex_);
      if (leaving_) return;
    }
    joiner->Save();
    Tell([](ComputerState& state) {
      state = {};
      state.step = ComputerStep::kDone;
      state.configured = true;
    });
  } catch (const std::exception& error) {
    Tell([&error](ComputerState& state) {
      // The code is used up once there is a number.
      if (state.step == ComputerStep::kNumber) state = {};
      state.busy = false;
      state.error = error.what();
    });
  }
}

StepText TextOf(const ComputerState& state) {
  switch (state.step) {
    case ComputerStep::kCode:
      return {
          Tr("Connect to your computer"),
          Tr("On the computer, open Mandu'a and choose Connect My Phone. "
             "Point the camera of this phone at the code that it shows, and "
             "touch the link that appears.") +
              "\n\n" +
              Tr("If the camera does not read it, choose there to type it, "
                 "and type it here.")};
    case ComputerStep::kConfirm:
      return {Tr("Is this your computer?"),
              Tr("The code leads to a computer of this Wi-Fi, at {0}. Go on "
                 "only if you see the code on your own computer.",
                 state.address) +
                  "\n\n" +
                  Tr("Your notes will be on both. If both have notes, they "
                     "will be combined, and nothing is deleted.")};
    case ComputerStep::kSend:
      return {Tr("Send the notes of this phone too?"),
              Tr("The notes on this phone will also go to that computer, at "
                 "{0}. Whoever uses it will be able to read them.",
                 state.address) +
                  "\n\n" +
                  Tr("If it is not yours, go back: nothing was sent yet.")};
    case ComputerStep::kNumber:
      return {Tr("Type this number on your computer"),
              Tr("It is asking for it now. So it knows that this is your "
                 "phone.")};
    case ComputerStep::kTaken:
      return {Tr("This phone is connected already"),
              Tr("It shares its notes with your other devices, so nothing was "
                 "changed.")};
    case ComputerStep::kDone:
      break;
  }
  return {Tr("You are connected"),
          Tr("Changes pass between both while your computer is on and Mandu'a "
             "is running there.")};
}

}  // namespace mandua::sync
