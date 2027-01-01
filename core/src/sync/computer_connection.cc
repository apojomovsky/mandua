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
                                       bool itself, Kind kind)
    : root_(std::move(root)), changed_(std::move(changed)), itself_(itself) {
  state_.kind = kind;
  // One that was removed, or that needs its passphrase, begins again.
  const bool known = DeviceJob(root_).ready();
  state_.again = known && MustConnect(root_);
  state_.configured = known && !state_.again;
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
    // Another app of this phone could wait there for its notes. In a computer
    // it could read them anyway, and there may be two folders.
    if (!itself_ && state_.kind == Kind::kPhone && IsThisDevice(code.address)) {
      throw std::invalid_argument(
          Tr("This code leads back to this phone. Use the one that your "
             "computer shows"));
    }
    state_.step =
        state_.configured ? ComputerStep::kTaken : ComputerStep::kConfirm;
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
  if (state_.step == ComputerStep::kConfirm ||
      state_.step == ComputerStep::kTaken) {
    Restart();
  }
  if (state_.step == ComputerStep::kSend) {
    if (state_.kind == Kind::kComputer) return Restart();
    state_.step = ComputerStep::kConfirm;
    state_.error.clear();
  }
}

void ComputerConnection::Restart() {
  ComputerState first;
  first.configured = state_.configured;
  first.again = state_.again;
  first.kind = state_.kind;
  state_ = std::move(first);
}

void ComputerConnection::Confirm(std::string name) {
  {
    const std::lock_guard lock(mutex_);
    if (state_.busy) return;
    if (state_.step == ComputerStep::kTaken) {
      state_.step = ComputerStep::kConfirm;
      if (state_.kind == Kind::kPhone) return;
    }
    if (state_.step != ComputerStep::kConfirm &&
        state_.step != ComputerStep::kSend) {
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
      const auto kind = state.kind;
      state = {};
      state.kind = kind;
      state.step = ComputerStep::kDone;
      state.configured = true;
    });
  } catch (const std::exception& error) {
    Tell([this, &error](ComputerState& state) {
      // The code is used up once there is a number.
      if (state.step == ComputerStep::kNumber) Restart();
      state.busy = false;
      state.error = error.what();
    });
  }
}

namespace {

StepText TextOfComputer(const ComputerState& state) {
  switch (state.step) {
    case ComputerStep::kCode:
    case ComputerStep::kConfirm:
      return {Tr("Type the code"),
              Tr("On the computer with your notes, choose Devices, Add a "
                 "Computer.")};
    case ComputerStep::kSend:
      return {Tr("Send the notes of this computer too?"),
              Tr("Whoever uses the other computer will be able to read the "
                 "notes of this one. Nothing was sent yet.")};
    case ComputerStep::kNumber:
      return {Tr("Type this number on the other computer"),
              Tr("It is asking for it now. So it knows that this is your "
                 "computer.")};
    case ComputerStep::kTaken:
      return {Tr("Use that computer from now on?"),
              Tr("This computer would leave its other devices. Its notes stay "
                 "here, and go to that computer.")};
    case ComputerStep::kDone:
      break;
  }
  return {Tr("You are connected"),
          Tr("Changes pass between both while the other computer is on and "
             "Mandu'a is running there.")};
}

}  // namespace

StepText TextOf(const ComputerState& state) {
  if (state.kind == Kind::kComputer) return TextOfComputer(state);
  switch (state.step) {
    case ComputerStep::kCode:
      return {state.again ? Tr("Connect this phone again")
                          : Tr("Connect to your computer"),
              (state.again ? Tr("Your notes are safe here.") + "\n\n" : "") +
                  Tr("1. On the computer, open Mandu'a and choose Devices, Add "
                     "a Phone.") +
                  "\n\n" +
                  Tr("2. Point the camera of this phone at the code, and touch "
                     "the link that appears.")};
    case ComputerStep::kConfirm:
      return {Tr("Is this your computer?"),
              Tr("Say yes only if it is your own computer that shows the "
                 "code.") +
                  "\n\n" +
                  Tr("Your notes will be on both. Nothing is deleted.")};
    case ComputerStep::kSend:
      return {Tr("Send the notes of this phone too?"),
              Tr("Whoever uses that computer will be able to read the notes of "
                 "this phone. Nothing was sent yet.")};
    case ComputerStep::kNumber:
      return {Tr("Type this number on your computer"),
              Tr("It is asking for it now. So it knows that this is your "
                 "phone.")};
    case ComputerStep::kTaken:
      return {Tr("Use this computer from now on?"),
              Tr("This phone would leave its other devices. Its notes stay "
                 "here, and go to this computer.")};
    case ComputerStep::kDone:
      break;
  }
  return {Tr("You are connected"),
          Tr("Changes pass between both while your computer is on and Mandu'a "
             "is running there.")};
}

}  // namespace mandua::sync
