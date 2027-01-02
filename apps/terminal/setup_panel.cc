#include "terminal/setup_panel.h"

#include <algorithm>
#include <exception>
#include <optional>
#include <string_view>
#include <utility>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/screen/string.hpp>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown.h"
#include "mandua/places.h"
#include "mandua/qr.h"

#include "terminal/colours.h"

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Event;
using sync::SetupStep;

constexpr int kWidth = 72;
// Fits a code, so that a terminal can select it whole.
constexpr int kWideWidth = 118;
// Of the page on how it works away from home.
constexpr int kPageWidth = 84;
constexpr int kPageStep = 10;

// Breaks text into rows, between words or, failing that, inside them.
std::vector<std::string> Rows(std::string_view text, int width) {
  std::vector<std::string> rows(1);
  int used = 0;
  std::size_t from = 0;
  while (from < text.size()) {
    const auto space = std::min(text.find(' ', from), text.size());
    std::string word(text.substr(from, space - from));
    from = space + 1;
    const int length = ftxui::string_width(word);
    if (used > 0 && used + 1 + length > width) {
      rows.emplace_back();
      used = 0;
    }
    if (used > 0) {
      rows.back() += ' ';
      ++used;
    }
    for (const auto& glyph : ftxui::Utf8ToGlyphs(word)) {
      if (used >= width) {
        rows.emplace_back();
        used = 0;
      }
      rows.back() += glyph;
      used += glyph.empty() ? 0 : ftxui::string_width(glyph);
    }
  }
  return rows;
}

Element Text(std::string_view text, int width) {
  ftxui::Elements lines;
  // By lines, as there may be several paragraphs.
  for (std::size_t from = 0; from <= text.size();) {
    const auto end = std::min(text.find('\n', from), text.size());
    for (auto& row : Rows(text.substr(from, end - from), width)) {
      lines.push_back(ftxui::text(std::move(row)));
    }
    from = end + 1;
  }
  return ftxui::vbox(std::move(lines));
}

// Two rows of squares in each line of text. Dark on light whatever the theme,
// as some cameras do not read the reverse.
Element Squares(const QrCode& code) {
  const int from = -kQrMargin;
  const int to = code.Size() + kQrMargin;
  ftxui::Elements lines;
  for (int y = from; y < to; y += 2) {
    std::string line;
    for (int x = from; x < to; ++x) {
      const bool above = !code.IsDark(x, y);
      const bool below = y + 1 < to && !code.IsDark(x, y + 1);
      line += above ? (below ? "█" : "▀") : (below ? "▄" : " ");
    }
    auto row = ftxui::text(std::move(line));
    // Without colours the letters are usually the light ones.
    if (UsedPalette() != Palette::kNone) {
      row = row | ftxui::color(ftxui::Color::White) |
            ftxui::bgcolor(ftxui::Color::Black);
    }
    lines.push_back(std::move(row));
  }
  return ftxui::hbox(
      {ftxui::filler(), ftxui::vbox(std::move(lines)), ftxui::filler()});
}

}  // namespace

SetupPanel::SetupPanel(const std::filesystem::path& root, Purpose purpose,
                       Host host)
    : root_(root),
      purpose_(purpose),
      host_(std::move(host)),
      // It is seen, as it may be typed from another screen.
      code_input_(Input(&code_, /*hidden=*/false)),
      secret_input_(Input(&secret_, /*hidden=*/true)),
      // It is seen, as it is chosen now and typed only once.
      passphrase_input_(Input(&passphrase_, /*hidden=*/false)),
      relay_input_(Input(&relay_, /*hidden=*/false)),
      number_input_(Input(&number_, /*hidden=*/false)),
      server_host_input_(Input(&server_host_, /*hidden=*/false)),
      server_user_input_(Input(&server_user_, /*hidden=*/false)),
      server_password_input_(Input(&server_password_, /*hidden=*/true)),
      // FTXUI shows no cursor in an empty field, so this takes its place.
      empty_(ftxui::Renderer([] {
        auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
        return ftxui::vbox({ftxui::hbox({cursor, ftxui::filler()})});
      })),
      setup_(root, host_.wake) {
  Add(empty_);
  Become(purpose);
}

// Goes on with something else, in the same place.
void SetupPanel::Become(Purpose purpose) {
  purpose_ = purpose;
  at_ = 0;
  cursor_ = 0;
  message_.clear();
  shown_ = false;
  if (purpose_ == Purpose::kShare) Invite();
  if (purpose_ == Purpose::kPhone || purpose_ == Purpose::kComputer) {
    BeginPhone(/*anew=*/false);
  }
  if (purpose_ == Purpose::kAway) {
    away_ = std::make_unique<sync::AwayChoice>(root_, host_.wake);
  }
  server_.reset();
  if (purpose_ == Purpose::kServer || purpose_ == Purpose::kUpdate) {
    if (host_.server) {
      server_ = host_.server(purpose_ == Purpose::kUpdate
                                 ? sync::ServerPurpose::kUpdate
                                 : sync::ServerPurpose::kSetUp);
    }
    // Otherwise one is installed by hand, and prints a code.
    if (!server_) return Become(Purpose::kConnect);
    const auto state = server_->State();
    server_step_ = state.step;
    server_host_ = state.host;
    server_user_ = state.user;
    controls_ = ServerControls(state);
    // Only the password is missing.
    if (state.updating && !state.user.empty() &&
        state.step == sync::ServerStep::kPlace) {
      at_ = 2;
    }
    return;
  }
  controls_ =
      phone_ ? PhoneControls(phone_->State()) : Controls(setup_.State());
}

void SetupPanel::BeginPhone(bool anew) {
  phone_ = std::make_unique<sync::PhoneConnection>(
      root_, host_.wake, sync::KdfCost(), sync::PhoneTiming(), anew,
      purpose_ == Purpose::kComputer ? sync::Kind::kComputer
                                     : sync::Kind::kPhone);
  told_ = phone_->State().configured;
  phone_step_ = phone_->State().step;
}

std::vector<SetupPanel::Control> SetupPanel::Choices() {
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{
        Control::Kind::kButton, std::move(label), nullptr, nullptr, nullptr,
        std::move(press)};
  };
  const auto to = [&, this](std::string label, Purpose purpose) {
    return button(std::move(label), [this, purpose] {
      Become(purpose);
    });
  };
  if (purpose_ == Purpose::kWhich) {
    return {to(Tr("This One"), Purpose::kComputer),
            to(Tr("The Other One"), Purpose::kConnect),
            to(Tr("Back"), Purpose::kStart)};
  }
  if (purpose_ == Purpose::kAnew) {
    return {to(Tr("Back"), Purpose::kConnect),
            button(Tr("Begin Again"), [this] {
              Become(Purpose::kConnect);
              BeginPhone(/*anew=*/true);
            })};
  }
  return {to(Tr("Add a Phone"), Purpose::kPhone),
          to(Tr("Add a Computer"), Purpose::kWhich),
          to(Tr("I Have a Code"), Purpose::kConnect),
          to(Tr("Add an Always-On Device"), Purpose::kServer),
          button(Tr("Close"), [this] {
            Leave();
          })};
}

void SetupPanel::Invite() {
  // Waits for the one before, which has answered.
  invitation_.reset();
  invitation_ = std::make_unique<sync::Invitation>(root_, host_.wake);
}

ftxui::Component SetupPanel::Input(std::string* text, bool hidden) {
  ftxui::InputOption option;
  option.multiline = false;
  option.password = hidden;
  option.cursor_position = &cursor_;
  option.transform = [](ftxui::InputState state) {
    return state.element;
  };
  auto input = ftxui::Input(text, option);
  Add(input);
  return input;
}

std::vector<SetupPanel::Control> SetupPanel::Controls(
    const sync::SetupState& state) {
  using Kind = Control::Kind;
  const auto field = [](std::string label, ftxui::Component input,
                        std::string* text) {
    return Control{Kind::kField, std::move(label), std::move(input),
                   text,         nullptr,          {}};
  };
  const auto toggle = [](std::string label, bool* value) {
    return Control{
        Kind::kToggle, std::move(label), nullptr, nullptr, value, {}};
  };
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{Kind::kButton, std::move(label), nullptr,
                   nullptr,       nullptr,          std::move(press)};
  };
  const auto submit = [this] {
    Submit();
  };
  const auto leave = [this] {
    Leave();
  };
  if (purpose_ == Purpose::kShare) {
    const auto invited = invitation_->State();
    if (invited.busy) return {button(Tr("Close"), leave)};
    if (invited.code.empty()) {
      return {button(Tr("Try Again"),
                     [this] {
                       Invite();
                     }),
              button(Tr("Close"), leave)};
    }
    return {button(Tr("Copy"),
                   [this] {
                     Copy(invitation_->State().code);
                   }),
            button(shown_ ? Tr("Hide the code") : Tr("Show the code"),
                   [this] {
                     shown_ = !shown_;
                   }),
            button(Tr("Close"), leave)};
  }
  if (purpose_ == Purpose::kAway) return AwayControls();
  if (purpose_ == Purpose::kStart || purpose_ == Purpose::kWhich ||
      purpose_ == Purpose::kAnew) {
    return Choices();
  }
  if (phone_) return PhoneControls(phone_->State());
  switch (state.step) {
    case SetupStep::kServer: {
      std::vector<Control> controls{field(Tr("Code"), code_input_, &code_),
                                    button(Tr("Continue"), submit)};
      // Without another device that works, this one can begin again.
      if (state.removed || state.forgotten) {
        controls.push_back(button(Tr("None of Them Works"), [this] {
          Become(Purpose::kAnew);
        }));
      }
      return controls;
    }
    case SetupStep::kUnlock: {
      std::vector<Control> controls{
          field(Tr("Passphrase or recovery key"), secret_input_, &secret_),
          button(Tr("Connect"), submit)};
      if (state.may_return) {
        const auto label = state.again ? Tr("I Have a Code") : Tr("Back");
        controls.push_back(button(label, [this] {
          setup_.Return();
          secret_.clear();
        }));
      }
      return controls;
    }
    case SetupStep::kCreate:
      return {field(Tr("Passphrase"), passphrase_input_, &passphrase_),
              button(Tr("Encrypt and Connect"), submit)};
    case SetupStep::kRecovery:
      return RecoveryControls(state.recovery_key);
    case SetupStep::kAway:
      return AwayControls();
    case SetupStep::kDone:
      break;
  }
  return {button(Tr("Close"), leave)};
}

std::vector<SetupPanel::Control> SetupPanel::RecoveryControls(
    const std::string& key) {
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{
        Control::Kind::kButton, std::move(label), nullptr, nullptr, nullptr,
        std::move(press)};
  };
  const auto submit = button(shown_ ? Tr("I Have It") : Tr("Continue"), [this] {
    Submit();
  });
  if (shown_) {
    return {submit, button(Tr("Copy"), [this, key] {
              Copy(key);
            })};
  }
  std::vector<Control> controls{button(Tr("Save the Sheet"),
                                       [this] {
                                         SaveSheet();
                                       }),
                                button(Tr("Show the Key Instead"), [this] {
                                  shown_ = true;
                                  saved_ = true;
                                  at_ = 0;
                                })};
  // Where it was saved is read first.
  if (saved_) controls.insert(controls.begin(), submit);
  return controls;
}

std::vector<SetupPanel::Control> SetupPanel::PhoneControls(
    const sync::PhoneState& state) {
  using Kind = Control::Kind;
  using sync::PhoneStep;
  const auto field = [](std::string label, ftxui::Component input,
                        std::string* text) {
    return Control{Kind::kField, std::move(label), std::move(input),
                   text,         nullptr,          {}};
  };
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{Kind::kButton, std::move(label), nullptr,
                   nullptr,       nullptr,          std::move(press)};
  };
  const auto submit = [this] {
    SubmitPhone();
  };
  const auto leave = [this] {
    Leave();
  };
  switch (state.step) {
    case PhoneStep::kUnlock:
      return {field(Tr("Passphrase or recovery key"), secret_input_, &secret_),
              button(Tr("Continue"), submit), button(Tr("Cancel"), leave)};
    case PhoneStep::kCreate:
      return {field(Tr("Passphrase"), passphrase_input_, &passphrase_),
              button(Tr("Continue"), submit), button(Tr("Cancel"), leave)};
    case PhoneStep::kRecovery:
      return RecoveryControls(state.recovery_key);
    case PhoneStep::kCode:
      if (state.link.empty() && state.kind == sync::Kind::kPhone) {
        return {button(Tr("New Code"), submit), button(Tr("Cancel"), leave)};
      }
      if (state.kind == sync::Kind::kComputer) {
        // Without a network there is still the long code.
        return {state.link.empty() ? button(Tr("New Code"), submit)
                                   : button(Tr("Cancel"), leave),
                button(Tr("Not on the Same Wi-Fi?"), [this] {
                  // It goes on sharing the notes meanwhile.
                  sharing_ = std::move(phone_);
                  Become(Purpose::kShare);
                })};
      }
      return {
          button(state.typing ? Tr("Scan It Instead") : Tr("Type It Instead"),
                 [this, typing = state.typing] {
                   phone_->Renew(!typing);
                 }),
          button(Tr("Cancel"), leave)};
    case PhoneStep::kNumber:
      return {field(Tr("Number"), number_input_, &number_),
              button(Tr("Connect"), submit), button(Tr("Cancel"), leave)};
    case PhoneStep::kDone:
      break;
  }
  return {button(Tr("Close"), leave)};
}

std::vector<SetupPanel::Control> SetupPanel::ServerControls(
    const sync::ServerSetupState& state) {
  using Kind = Control::Kind;
  using sync::ServerStep;
  const auto field = [](std::string label, ftxui::Component input,
                        std::string* text) {
    return Control{Kind::kField, std::move(label), std::move(input),
                   text,         nullptr,          {}};
  };
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{Kind::kButton, std::move(label), nullptr,
                   nullptr,       nullptr,          std::move(press)};
  };
  const auto submit = [this] {
    SubmitServer();
  };
  const auto leave = [this] {
    Leave();
  };
  switch (state.step) {
    case ServerStep::kCreate:
      return {field(Tr("Passphrase"), passphrase_input_, &passphrase_),
              button(Tr("Continue"), submit), button(Tr("Cancel"), leave)};
    case ServerStep::kRecovery:
      return RecoveryControls(state.recovery_key);
    case ServerStep::kPlace: {
      std::vector<Control> controls;
      if (state.problem != sync::ServerProblem::kHasOne) {
        controls = {
            field(Tr("Its name or address"), server_host_input_, &server_host_),
            field(Tr("Your user there"), server_user_input_, &server_user_),
            field(Tr("Password there"), server_password_input_,
                  &server_password_),
            button(state.updating ? Tr("Update It") : Tr("Set It Up"), submit)};
      }
      if (state.problem == sync::ServerProblem::kTaken) {
        controls.push_back(button(Tr("I Have a Code"), [this] {
          Become(Purpose::kConnect);
        }));
      }
      if (state.problem == sync::ServerProblem::kOtherKey) {
        controls.push_back(button(Tr("It Was Installed Anew"), [this] {
          server_->Install(
              {server_host_, server_user_, server_password_, /*anew=*/true});
        }));
      }
      controls.push_back(button(Tr("What Do I Need?"), [this] {
        explaining_ = true;
        scroll_ = 0;
      }));
      controls.push_back(button(Tr("Cancel"), leave));
      return controls;
    }
    case ServerStep::kWorking:
      return {button(Tr("Close"), leave), button(Tr("Cancel"), [this] {
                server_->Cancel();
              })};
    case ServerStep::kDone:
      break;
  }
  return {button(Tr("Close"), leave)};
}

void SetupPanel::SubmitServer() {
  using sync::ServerStep;
  message_.clear();
  switch (server_step_) {
    case ServerStep::kCreate:
      return server_->Create(passphrase_);
    case ServerStep::kRecovery:
      return saved_ ? server_->ConfirmSaved() : Leave();
    case ServerStep::kPlace:
      // It may fail before this is drawn again, and then begins at the top too.
      server_step_ = ServerStep::kWorking;
      return server_->Install({server_host_, server_user_, server_password_});
    case ServerStep::kWorking:
    case ServerStep::kDone:
      return;
  }
}

void SetupPanel::RefreshServer() {
  const auto state = server_->State();
  if (state.step != server_step_) {
    server_step_ = state.step;
    at_ = 0;
    cursor_ = 0;
    message_.clear();
    if (state.step == sync::ServerStep::kDone) {
      server_password_.clear();
      if (host_.configured) host_.configured();
      if (sync::AsksAboutAway(root_)) return Become(Purpose::kAway);
    }
  }
  controls_ = ServerControls(state);
  at_ = std::min(at_, controls_.size() - 1);
}

// What is typed goes on by itself once it is whole.
void SetupPanel::EnterNumber() {
  if (!phone_ && !server_ && !away_ && !join_ && step_ == SetupStep::kServer &&
      sync::IsShortCode(code_)) {
    return Submit();
  }
  constexpr std::size_t digits = 4;
  if (phone_ && phone_step_ == sync::PhoneStep::kNumber &&
      number_.size() == digits) {
    SubmitPhone();
  }
}

void SetupPanel::SubmitPhone() {
  using sync::PhoneStep;
  message_.clear();
  switch (phone_step_) {
    case PhoneStep::kUnlock:
      return phone_->Unlock(secret_);
    case PhoneStep::kCreate:
      return phone_->Create(passphrase_);
    case PhoneStep::kRecovery:
      return saved_ ? phone_->ConfirmSaved() : Leave();
    case PhoneStep::kCode:
      return phone_->Renew(phone_->State().typing);
    case PhoneStep::kNumber:
      // Pressing Enter too is not another try.
      if (std::exchange(tried_, number_) != number_) phone_->Enter(number_);
      return;
    case PhoneStep::kDone:
      return;
  }
}

void SetupPanel::RefreshPhone() {
  const auto state = phone_->State();
  if (state.step != phone_step_) {
    phone_step_ = state.step;
    at_ = 0;
    cursor_ = 0;
    number_.clear();
    tried_.clear();
    shown_ = false;
    message_.clear();
  }
  controls_ = PhoneControls(state);
  at_ = std::min(at_, controls_.size() - 1);
  if (state.configured && !std::exchange(told_, true) && host_.configured) {
    host_.configured();
  }
}

Element SetupPanel::DrawPhone(const sync::PhoneState& state, int width,
                              int rows) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  if (state.step == sync::PhoneStep::kRecovery) {
    return shown_ ? Text(state.recovery_key, width) | bold : emptyElement();
  }
  if (state.link.empty()) return emptyElement();
  if (state.typing) return Text(state.code, width) | bold;
  const QrCode code(state.link);
  const int side = code.Size() + 2 * kQrMargin;
  // Around it are the border, the title, the explanation and the buttons.
  constexpr int around = 12;
  if (side > width || (side + 1) / 2 + around > rows) {
    return Text(Tr("The code does not fit here. Make the window larger, or "
                   "type it instead."),
                width) |
           color(Colours().warning);
  }
  return Squares(code);
}

std::vector<SetupPanel::Control> SetupPanel::AwayControls() {
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{
        Control::Kind::kButton, std::move(label), nullptr, nullptr, nullptr,
        std::move(press)};
  };
  const auto swap = [this] {
    owning_ = !owning_;
    at_ = 0;
  };
  if (owning_) {
    return {Control{Control::Kind::kField,
                    Tr("Address of your relay"),
                    relay_input_,
                    &relay_,
                    nullptr,
                    {}},
            button(Tr("Use It"),
                   [this] {
                     Submit();
                   }),
            button(Tr("Back"), swap)};
  }
  // First what answers nothing, as Enter may have been pressed before.
  std::vector<Control> controls{button(Tr("How does this work?"),
                                       [this] {
                                         explaining_ = true;
                                         scroll_ = 0;
                                       }),
                                button(Tr("Use a Relay"),
                                       [this] {
                                         Choose(/*relay=*/true);
                                       }),
                                button(Tr("Only at Home"), [this] {
                                  Choose(/*relay=*/false);
                                })};
  // To connect there is enough to decide; it can be changed in Devices.
  if (away_) controls.push_back(button(Tr("My Own Relay..."), swap));
  return controls;
}

void SetupPanel::Choose(bool relay) {
  if (!away_) return setup_.Choose(relay);
  chosen_ = true;
  away_->Choose(relay ? sync::PublicRelays() : std::vector<std::string>());
}

std::vector<SetupPanel::Control> SetupPanel::JoinControls(
    const sync::ComputerState& state) {
  using sync::ComputerStep;
  const auto button = [](std::string label, std::function<void()> press) {
    return Control{
        Control::Kind::kButton, std::move(label), nullptr, nullptr, nullptr,
        std::move(press)};
  };
  const auto leave = [this] {
    Leave();
  };
  if (state.step == ComputerStep::kDone) return {button(Tr("Close"), leave)};
  // What sends the notes is not done by somebody who only pressed Enter.
  std::vector<Control> controls{button(Tr("Cancel"), leave)};
  if (!state.busy && !state.error.empty()) {
    controls.insert(controls.begin(), button(Tr("Type Another Code"), [this] {
                      join_.reset();
                      code_.clear();
                      Become(Purpose::kConnect);
                    }));
  } else if (state.step == ComputerStep::kSend) {
    controls.push_back(button(Tr("Send My Notes"), [this] {
      Join();
    }));
  } else if (state.step == ComputerStep::kTaken) {
    controls.push_back(button(Tr("Use That One"), [this] {
      Join();
    }));
  }
  return controls;
}

void SetupPanel::Join() {
  join_->Confirm(CurrentPlaces().device_name);
}

void SetupPanel::RefreshJoin() {
  const auto state = join_->State();
  if (state.step != join_step_) {
    join_step_ = state.step;
    at_ = 0;
    if (state.step == sync::ComputerStep::kDone) {
      if (host_.configured) host_.configured();
      if (sync::AsksAboutAway(root_)) {
        join_.reset();
        return Become(Purpose::kAway);
      }
    }
  }
  controls_ = JoinControls(state);
  at_ = std::min(at_, controls_.size() - 1);
}

bool SetupPanel::Busy() const {
  // Meanwhile it can be cancelled.
  if (join_) return false;
  if (phone_) return phone_->State().busy;
  if (server_) {
    const auto state = server_->State();
    // Meanwhile it can be closed or cancelled.
    return state.busy && state.step != sync::ServerStep::kWorking;
  }
  return away_ ? away_->State().busy : setup_.State().busy;
}

void SetupPanel::Refresh() {
  if (join_) return RefreshJoin();
  if (phone_) return RefreshPhone();
  if (server_) return RefreshServer();
  if (away_ && chosen_) {
    const auto state = away_->State();
    if (!state.busy && state.error.empty()) closed_ = true;
  }
  const auto state = setup_.State();
  if (state.step != step_) {
    step_ = state.step;
    at_ = 0;
    cursor_ = 0;
    message_.clear();
  }
  controls_ = Controls(state);
  at_ = std::min(at_, controls_.size() - 1);
  if (state.configured && !std::exchange(told_, true) && host_.configured) {
    host_.configured();
  }
}

bool SetupPanel::MayLeave() const {
  if (join_) return true;
  if (server_) return server_->State().may_leave;
  return phone_ ? phone_->State().may_leave : setup_.State().may_leave;
}

void SetupPanel::Leave() {
  if (phone_ && phone_step_ == sync::PhoneStep::kDone &&
      sync::AsksAboutAway(root_)) {
    sharing_ = std::move(phone_);
    return Become(Purpose::kAway);
  }
  if (MayLeave()) {
    closed_ = true;
  } else {
    message_ = Busy() ? Tr("Your notes are being encrypted, one moment.")
                      : Tr("Save the recovery sheet first.");
  }
}

void SetupPanel::Copy(const std::string& text) {
  if (!host_.copy) return;
  host_.copy(text);
  message_ =
      purpose_ == Purpose::kShare
          ? Tr("Sent to the clipboard. If your terminal does not allow it, "
               "show the code and select it holding Shift.")
          : Tr("Sent to the clipboard. If your terminal does not allow it, "
               "select it holding Shift.");
}

void SetupPanel::SaveSheet() {
  if (!host_.sheet) return;
  try {
    message_ =
        Tr("Saved to {0}",
           ShortPath(host_.sheet(server_  ? server_->State().recovery_key
                                 : phone_ ? phone_->State().recovery_key
                                          : setup_.State().recovery_key))) +
        ". " + Tr("Print it and keep it on paper. Then delete the file.");
    saved_ = true;
    at_ = 0;
  } catch (const std::exception& error) {
    message_ = error.what();
  }
}

void SetupPanel::Submit() {
  if (phone_) return SubmitPhone();
  if (server_) return SubmitServer();
  message_.clear();
  if (away_) {
    chosen_ = true;
    return away_->UseOwn(relay_);
  }
  switch (step_) {
    case SetupStep::kServer:
      if (!sync::IsShortCode(code_)) return setup_.Join(code_);
      join_ = std::make_unique<sync::ComputerConnection>(
          root_, host_.wake, /*itself=*/false, sync::Kind::kComputer);
      join_->Take(code_);
      join_step_ = join_->State().step;
      if (join_step_ == sync::ComputerStep::kConfirm) Join();
      return Refresh();
    case SetupStep::kUnlock:
      return setup_.Unlock(secret_);
    case SetupStep::kCreate:
      return setup_.Create(passphrase_);
    case SetupStep::kRecovery:
      return saved_ ? setup_.ConfirmSaved() : Leave();
    case SetupStep::kAway:
    case SetupStep::kDone:
      return;
  }
}

void SetupPanel::Move(int step) {
  const auto count = std::ssize(controls_);
  at_ = static_cast<std::size_t>(
      (static_cast<std::ptrdiff_t>(at_) + step + count) % count);
  if (const auto* text = controls_[at_].text) {
    cursor_ = static_cast<int>(text->size());
  }
}

void SetupPanel::Enter() {
  // By value, as pressing may change the controls.
  const Control control = controls_[at_];
  if (control.kind == Control::Kind::kToggle) {
    *control.value = !*control.value;
  } else if (control.kind == Control::Kind::kButton) {
    control.press();
  } else if (at_ + 1 < controls_.size() &&
             controls_[at_ + 1].kind == Control::Kind::kField) {
    Move(1);
  } else {
    Submit();
  }
}

bool SetupPanel::OnEvent(Event event) {
  Refresh();
  if (explaining_) {
    if (event == Event::Escape || event == Event::Return ||
        event == Event::Character('q')) {
      explaining_ = false;
    } else if (event == Event::ArrowDown || event == Event::Character('j')) {
      ++scroll_;
    } else if (event == Event::ArrowUp || event == Event::Character('k')) {
      --scroll_;
    } else if (event == Event::PageDown || event == Event::Character(' ')) {
      scroll_ += kPageStep;
    } else if (event == Event::PageUp) {
      scroll_ -= kPageStep;
    }
    return true;
  }
  if (event == Event::Escape) {
    Leave();
    return true;
  }
  if (Busy()) return true;
  const Control& control = controls_[at_];
  if (event == Event::Tab || event == Event::ArrowDown) {
    Move(1);
  } else if (event == Event::TabReverse || event == Event::ArrowUp) {
    Move(-1);
  } else if (event == Event::Return) {
    Enter();
  } else if (control.kind == Control::Kind::kField) {
    control.input->OnEvent(std::move(event));
    EnterNumber();
  } else if (event == Event::Character(' ')) {
    Enter();
  }
  return true;
}

void SetupPanel::Paste(std::string text) {
  Refresh();
  const Control& control = controls_[at_];
  if (control.kind != Control::Kind::kField || Busy()) return;
  // Copying may bring the blank lines around it.
  text.erase(0, std::min(text.find_first_not_of(" \n"), text.size()));
  text.resize(std::min(text.find('\n'), text.size()));
  if (text.empty()) return;
  control.input->OnEvent(Event::Character(std::move(text)));
  EnterNumber();
}

void SetupPanel::Point(const ftxui::Mouse& mouse) {
  if (explaining_) {
    if (mouse.button == ftxui::Mouse::WheelDown) scroll_ += 3;
    if (mouse.button == ftxui::Mouse::WheelUp) scroll_ -= 3;
    return;
  }
  if (mouse.button != ftxui::Mouse::Left ||
      mouse.motion != ftxui::Mouse::Pressed || Busy()) {
    return;
  }
  Refresh();
  for (std::size_t i = 0; i < std::min(controls_.size(), boxes_.size()); ++i) {
    if (!boxes_[i].Contain(mouse.x, mouse.y)) continue;
    at_ = i;
    Move(0);
    if (controls_[i].kind != Control::Kind::kField) Enter();
    return;
  }
}

ftxui::Component SetupPanel::ActiveChild() {
  const Control& control = controls_[at_];
  if (control.kind != Control::Kind::kField) return nullptr;
  return control.text->empty() ? empty_ : control.input;
}

Element SetupPanel::DrawPage(int columns, int rows) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  const int width = std::min(kPageWidth, std::max(columns - 6, 20));
  targets_ = {};
  auto page = RenderMarkdown(
      markdown::Parse(server_ ? sync::ServerGuide() : sync::AwayPage()),
      targets_, diagrams_, width);
  // Above and below are the title, the keys and the border.
  const int height = std::max(rows - 9, 4);
  auto content = std::move(page) | size(WIDTH, EQUAL, width);
  // Laid out, as before that a paragraph seems to need one line.
  const int lines = Dimension::Fit(content, /*extend_beyond_screen=*/true).dimy;
  scroll_ = std::clamp(scroll_, 0, std::max(lines - height, 0));
  // The line that the frame keeps in sight is the last one.
  const int last = scroll_ == 0 ? 0 : scroll_ + height - 1;
  auto box =
      hbox({text(" "),
            vbox({text(server_ ? Tr("What you need") : Tr("Away from home")) |
                      bold | color(Colours().accent),
                  text(""),
                  std::move(content) | focusPosition(0, last) | yframe |
                      size(HEIGHT, LESS_THAN, height),
                  text(""),
                  text(Tr("↑↓ move  Esc back")) | color(Colours().muted)}) |
                flex,
            text(" ")}) |
      size(WIDTH, EQUAL, width + 2) | border | bgcolor(Colours().sidebar) |
      clear_under;
  return vbox({text(""), hbox({filler(), std::move(box), filler()}), filler()});
}

Element SetupPanel::Draw(int columns, int screen_rows) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  Refresh();
  if (explaining_) return DrawPage(columns, screen_rows);
  auto state = setup_.State();
  if (away_) {
    const auto away = away_->State();
    state = {};
    state.step = SetupStep::kAway;
    state.busy = away.busy;
    state.error = away.error;
  }
  const auto phone = phone_ ? phone_->State() : sync::PhoneState();
  if (phone_) {
    state = {};
    state.busy = phone.busy;
    state.error = phone.error;
  }
  const auto join = join_ ? join_->State() : sync::ComputerState();
  if (join_) {
    state = {};
    state.error = join.error;
  }
  const auto server = server_ ? server_->State() : sync::ServerSetupState();
  if (server_) {
    state = {};
    state.busy = server.busy && server.step != sync::ServerStep::kWorking;
    state.error = server.error;
  }
  const bool share = purpose_ == Purpose::kShare;
  // Inside the border and a blank on each side.
  const int room = std::max(columns - 6, 20);
  const int width = std::min(share && shown_ ? kWideWidth : kWidth, room);

  const auto told =
      phone_    ? sync::TextOf(phone)
      : join_   ? sync::TextOf(join)
      : server_ ? sync::TextOf(server)
      : purpose_ == Purpose::kStart
          ? sync::StepText{Tr(sync::kStartTitle), Tr(sync::kStartHelp)}
      : purpose_ == Purpose::kWhich
          ? sync::StepText{Tr(sync::kWhichTitle), Tr(sync::kWhichHelp)}
      : purpose_ == Purpose::kAnew
          ? sync::StepText{Tr(sync::kAnewTitle), Tr(sync::kAnewHelp)}
          : sync::TextOf(state);
  Elements rows{
      text(share ? Tr("Type this code on the other computer") : told.title) |
          bold | color(Colours().accent),
      text(""), Text(share ? Tr(sync::kDeviceHelp) : told.explanation, width),
      text("")};
  if (share) {
    const auto invited = invitation_->State();
    rows.push_back(invited.busy
                       ? text(Tr("Making a code…")) | color(Colours().muted)
                   : invited.code.empty()
                       ? Text(invited.error, width) | color(Colours().warning)
                   : shown_ ? Text(invited.code, width) | bold
                            : text("mandua://••••••••") | bold);
    rows.push_back(text(""));
  } else if (phone_) {
    if (phone.step == sync::PhoneStep::kRecovery || !phone.link.empty()) {
      rows.push_back(DrawPhone(phone, width, screen_rows));
      rows.push_back(text(""));
    }
  } else if (join_) {
    if (!join.number.empty()) {
      rows.push_back(text(join.number) | bold | hcenter);
      rows.push_back(text(""));
    }
    if (join.busy) {
      rows.push_back(
          text(join.number.empty() ? Tr("One moment…") : Tr("Waiting...")) |
          color(Colours().muted));
      rows.push_back(text(""));
    }
  } else if (server_) {
    const auto lines = sync::LinesOf(server);
    for (std::size_t i = 0; i < lines.size(); ++i) {
      rows.push_back(text((i + 1 < lines.size() ? "✓ " : "● ") + lines[i]));
    }
    if (server.step == sync::ServerStep::kRecovery && shown_) {
      rows.push_back(Text(server.recovery_key, width) | bold);
    }
    if (rows.size() > 4) rows.push_back(text(""));
  } else if (state.step == SetupStep::kRecovery && shown_) {
    rows.push_back(Text(state.recovery_key, width) | bold);
    rows.push_back(text(""));
  } else if (away_) {
    rows.push_back(text(Tr("Now: {0}.", sync::AwayLabel(away_->State().away))) |
                   color(Colours().muted));
    rows.push_back(text(""));
  } else if (state.step == SetupStep::kDone) {
    rows.push_back(
        Text(sync::Describe(host_.status ? host_.status() : sync::AutoStatus()),
             width));
    rows.push_back(text(""));
  }

  boxes_.resize(controls_.size());
  for (std::size_t i = 0; i < controls_.size(); ++i) {
    const auto& control = controls_[i];
    const bool here = i == at_ && !state.busy;
    if (control.kind == Control::Kind::kField) {
      auto input = here && control.text->empty() ? empty_->Render()
                                                 : control.input->Render();
      rows.push_back(
          vbox({text(control.label) | color(Colours().muted),
                hbox({text(here ? "› " : "  ") | color(Colours().accent),
                      input | flex}) |
                    Underlaid(),
                text("")}) |
          reflect(boxes_[i]));
      continue;
    }
    std::string label = control.label;
    if (control.kind == Control::Kind::kToggle) {
      label = (*control.value ? "☑ " : "☐ ") + label;
    }
    auto row = hbox({text((here ? "› " : "  ") + label + " ")});
    if (here)
      row = row | bold | Highlighted() | ftxui::focusCursorBlockBlinking;
    rows.push_back(hbox({row | reflect(boxes_[i]), filler()}));
  }

  const std::string& problem = message_.empty() ? state.error : message_;
  if (state.busy || !problem.empty()) {
    rows.push_back(text(""));
    rows.push_back(state.busy ? text(phone_ || server_
                                         ? Tr("One moment…")
                                         : Tr("Contacting your device…")) |
                                    color(Colours().muted)
                              : Text(problem, width) | color(Colours().accent));
  }
  Elements padded;
  for (auto& row : rows) {
    padded.push_back(hbox({text(" "), std::move(row) | flex, text(" ")}));
  }
  auto box = vbox(std::move(padded)) | size(WIDTH, EQUAL, width + 2) | border |
             bgcolor(Colours().sidebar) | clear_under;
  return vbox({text(""), hbox({filler(), std::move(box), filler()}), filler()});
}

}  // namespace mandua
