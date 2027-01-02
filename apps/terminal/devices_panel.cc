#include "terminal/devices_panel.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <utility>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>

#include "mandua/language.h"
#include "mandua/sync/away.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/server_setup.h"

#include "terminal/colours.h"

namespace mandua {
namespace {

using ftxui::Event;

constexpr int kWidth = 64;
// Of everything but the devices.
constexpr int kOtherRows = 21;

}  // namespace

DevicesPanel::DevicesPanel(const std::filesystem::path& root,
                           std::function<void()> wake)
    // FTXUI shows no cursor in an empty field, so this takes its place.
    : empty_(ftxui::Renderer([] {
        auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
        return ftxui::hbox({cursor, ftxui::filler()});
      })),
      shares_(sync::SharesItself(root)),
      departure_(sync::DepartureHelp(root)),
      list_(root, std::move(wake)) {
  ftxui::InputOption option;
  option.multiline = false;
  option.cursor_position = &cursor_;
  option.transform = [](ftxui::InputState state) {
    return state.element;
  };
  input_ = ftxui::Input(&name_, option);
  Add(input_);
  Add(empty_);
  if (const auto away = sync::AwayChoice(root).State(); away.possible) {
    away_ = sync::AwayLabel(away.away);
  }
}

void DevicesPanel::Away() {
  if (away_.empty()) return;
  Want(Wish::kAway);
}

bool DevicesPanel::MayUpdate() const {
  return state_.outdated && sync::ServerSetup::IsPossible();
}

void DevicesPanel::Refresh() {
  state_ = list_.State();
  if (state_.left) return Want(Wish::kLeft);
  if (state_.cannot_leave && std::exchange(leaving_, false)) anyway_ = true;
  const auto& devices = state_.devices;
  if (devices.empty()) return;
  if (std::none_of(devices.begin(), devices.end(), [this](const auto& device) {
        return device.id == chosen_;
      })) {
    chosen_ = devices.front().id;
    naming_ = false;
    removing_ = false;
  }
}

void DevicesPanel::Move(int step) {
  const auto& devices = state_.devices;
  if (devices.empty()) return;
  const auto at = std::find_if(devices.begin(), devices.end(),
                               [this](const auto& device) {
                                 return device.id == chosen_;
                               }) -
                  devices.begin();
  chosen_ = devices[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(
                        at + step, 0, std::ssize(devices) - 1))]
                .id;
}

void DevicesPanel::Name() {
  if (state_.busy || !state_.current) return;
  for (const auto& device : state_.devices) {
    if (device.id != chosen_) continue;
    name_ = device.name;
    cursor_ = static_cast<int>(name_.size());
    naming_ = true;
  }
}

void DevicesPanel::Accept() {
  naming_ = false;
  list_.Rename(chosen_, name_);
}

const sync::Device* DevicesPanel::Chosen() const {
  for (const auto& device : state_.devices) {
    if (device.id == chosen_) return &device;
  }
  return nullptr;
}

void DevicesPanel::AskToRemove() {
  const auto* device = Chosen();
  // Leaving needs nobody else.
  removing_ = device && !state_.busy && (device->ours || state_.current);
}

void DevicesPanel::Want(Wish wish) {
  wish_ = wish;
  closed_ = true;
}

bool DevicesPanel::OnEvent(Event event) {
  Refresh();
  if (naming_) {
    if (event == Event::Escape) {
      naming_ = false;
    } else if (event == Event::Return) {
      Accept();
    } else {
      input_->OnEvent(std::move(event));
    }
    return true;
  }
  if (removing_ || anyway_) {
    const bool yes =
        event == Event::Character('y') ||
        (Spoken() == Language::kSpanish && event == Event::Character('s'));
    const bool no = event == Event::Escape || event == Event::Character('n');
    if (!yes && !no) return true;
    const auto* device = Chosen();
    if (yes && anyway_) {
      list_.Leave(/*anyway=*/true);
    } else if (yes && device != nullptr && device->ours) {
      leaving_ = true;
      list_.Leave(/*anyway=*/false);
    } else if (yes) {
      list_.Remove(chosen_);
    }
    removing_ = false;
    anyway_ = false;
    return true;
  }
  if (event == Event::Escape || event == Event::Character('q')) {
    closed_ = true;
  } else if (event == Event::ArrowDown || event == Event::Character('j')) {
    Move(1);
  } else if (event == Event::ArrowUp || event == Event::Character('k')) {
    Move(-1);
  } else if (event == Event::Return || event == Event::Character('r') ||
             event == Event::F2) {
    Name();
  } else if (event == Event::Character('a')) {
    Want(Wish::kPhone);
  } else if (event == Event::Character('c')) {
    Want(Wish::kComputer);
  } else if (event == Event::Character('o') && shares_) {
    Want(Wish::kAlwaysOn);
  } else if (event == Event::Character('u') && MayUpdate()) {
    Want(Wish::kUpdate);
  } else if (event == Event::Character('w')) {
    Away();
  } else if (event == Event::Character('d') || event == Event::Delete) {
    AskToRemove();
  }
  return true;
}

void DevicesPanel::Paste(std::string text) {
  Refresh();
  if (!naming_) return;
  text.resize(std::min(text.find('\n'), text.size()));
  if (!text.empty()) input_->OnEvent(Event::Character(std::move(text)));
}

void DevicesPanel::Point(const ftxui::Mouse& mouse) {
  Refresh();
  if (naming_ || removing_ || anyway_) return;
  if (mouse.button == ftxui::Mouse::WheelDown) return Move(1);
  if (mouse.button == ftxui::Mouse::WheelUp) return Move(-1);
  if (mouse.button != ftxui::Mouse::Left ||
      mouse.motion != ftxui::Mouse::Pressed) {
    return;
  }
  if (phone_box_.Contain(mouse.x, mouse.y)) return Want(Wish::kPhone);
  if (computer_box_.Contain(mouse.x, mouse.y)) return Want(Wish::kComputer);
  if (shares_ && always_box_.Contain(mouse.x, mouse.y)) {
    return Want(Wish::kAlwaysOn);
  }
  if (MayUpdate() && update_box_.Contain(mouse.x, mouse.y)) {
    return Want(Wish::kUpdate);
  }
  if (!away_.empty() && away_box_.Contain(mouse.x, mouse.y)) return Away();
  if (close_box_.Contain(mouse.x, mouse.y)) {
    closed_ = true;
    return;
  }
  for (std::size_t i = 0; i < std::min(boxes_.size(), state_.devices.size());
       ++i) {
    if (!boxes_[i].Contain(mouse.x, mouse.y)) continue;
    // Again on the same one names it.
    if (std::exchange(chosen_, state_.devices[i].id) == chosen_) Name();
    return;
  }
}

ftxui::Component DevicesPanel::ActiveChild() {
  if (!naming_) return nullptr;
  return name_.empty() ? empty_ : input_;
}

ftxui::Element DevicesPanel::Draw(int columns, int rows) {
  using namespace ftxui;  // NOLINT(google-build-using-namespace)
  Refresh();
  const int width = std::min(kWidth, std::max(columns - 6, 20));
  const auto now = std::chrono::system_clock::now();
  Elements lines;
  boxes_.resize(state_.devices.size());
  for (std::size_t i = 0; i < state_.devices.size(); ++i) {
    const auto& device = state_.devices[i];
    const bool here = device.id == chosen_;
    auto mark = text(here ? "› " : "  ") | color(Colours().accent);
    if (here && naming_) {
      auto field = name_.empty() ? empty_->Render() : input_->Render();
      lines.push_back(hbox({std::move(mark), std::move(field) | flex}) |
                      Underlaid() | reflect(boxes_[i]));
      continue;
    }
    auto line =
        hbox({std::move(mark), text(device.name) | flex_shrink, filler(),
              text("  " + sync::DeviceLabel(device, now) + " ") |
                  color(Colours().muted)});
    if (here)
      line =
          line | bold | Highlighted() | focus | ftxui::focusCursorBlockBlinking;
    lines.push_back(std::move(line) | reflect(boxes_[i]));
  }
  Elements all{text(Tr("Devices")) | bold | color(Colours().accent), text(""),
               paragraph(Tr(sync::kDevicesHelp)), text("")};
  if (!lines.empty()) {
    all.push_back(vbox(std::move(lines)) | yframe |
                  size(HEIGHT, LESS_THAN, std::max(rows - kOtherRows, 3)));
    all.push_back(text(""));
  }
  const auto finish = [&] {
    auto box = hbox({text(" "), vbox(std::move(all)) | flex, text(" ")}) |
               size(WIDTH, EQUAL, width + 2) | border |
               bgcolor(Colours().sidebar) | clear_under;
    return vbox(
        {text(""), hbox({filler(), std::move(box), filler()}), filler()});
  };
  if (anyway_) {
    all.push_back(paragraph(Tr(sync::kLeaveAnywayQuestion)) | bold);
    all.push_back(paragraph(Tr(sync::kLeaveAnywayHelp)));
    return finish();
  }
  if (const auto* device = Chosen(); removing_ && device) {
    all.push_back(paragraph(device->ours ? Tr(sync::kDepartureQuestion)
                                         : sync::RemovalQuestion(*device)) |
                  bold);
    all.push_back(
        paragraph(device->ours ? departure_ : Tr(sync::kRemovalHelp)));
    return finish();
  }
  const bool wrong = state_.unreachable || !state_.error.empty();
  all.push_back(paragraph(sync::DeviceListNote(state_, now)) |
                color(wrong ? Colours().warning : Colours().muted));
  all.push_back(text(""));
  if (!away_.empty()) {
    all.push_back(paragraph(Tr("Away from home: {0}", away_)) |
                  reflect(away_box_));
    all.push_back(text(""));
  }
  if (MayUpdate()) {
    all.push_back(hbox({paragraph(Tr(sync::kUpdateNotice)) | flex,
                        text("  " + Tr("Update It") + " (u)") |
                            color(Colours().accent) | reflect(update_box_)}));
    all.push_back(text(""));
  }
  if (shares_) {
    all.push_back(hbox({text(Tr("Works while this computer is on")), filler(),
                        text(Tr("Add an Always-On Device")) |
                            color(Colours().accent) | reflect(always_box_)}));
    all.push_back(text(""));
  }
  all.push_back(hbox(
      {text(Tr("Add a Phone")) | color(Colours().accent) | reflect(phone_box_),
       text("   "),
       text(Tr("Add a Computer")) | color(Colours().accent) |
           reflect(computer_box_),
       filler(), text(Tr("Close")) | reflect(close_box_)}));
  return finish();
}

std::string DevicesPanel::Keys() const {
  const auto* device = Chosen();
  const bool leaves = anyway_ || (removing_ && device && device->ours);
  return leaves                           ? Tr("y disconnect   Esc cancel")
         : removing_ && device != nullptr ? Tr("y remove   Esc cancel")
         : away_.empty()
             ? Tr("↑↓ move  ⏎ rename  d remove  a phone  c computer  Esc close")
             : Tr("↑↓ move  ⏎ rename  d remove  a phone  c computer  w away");
}

}  // namespace mandua
