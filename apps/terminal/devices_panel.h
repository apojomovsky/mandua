#pragma once

#include <cstddef>
#include <deque>
#include <filesystem>
#include <functional>
#include <string>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/sync/devices.h"

namespace mandua {

/** @brief Panel over the terminal app with the devices that share the notes. */
class DevicesPanel : public ftxui::ComponentBase {
 public:
  /** @brief Creates the panel, which asks the server at once.
   * @param root Notes directory, connected to a server.
   * @param wake Draws again; called on another thread, may be empty.
   */
  DevicesPanel(const std::filesystem::path& root, std::function<void()> wake);

  /** @brief Tells which keys do something now.
   * @return One line.
   */
  [[nodiscard]] std::string Keys() const;

  /** @brief Tells whether the user is done with it.
   * @return True once it can be removed.
   */
  [[nodiscard]] bool Closed() const { return closed_; }

  /** @brief What it was closed for. */
  enum class Wish {
    /** @brief Nothing more. */
    kNothing,
    /** @brief Connecting a phone. */
    kPhone,
    /** @brief Connecting another computer. */
    kComputer,
    /** @brief Connecting a device that is always on. */
    kAlwaysOn,
    /** @brief Updating the one that there is. */
    kUpdate,
    /** @brief Nothing more, as this device was disconnected. */
    kLeft,
    /** @brief Choosing what to do away from home. */
    kAway,
  };

  /** @brief Gets what it was closed for.
   * @return What is wanted next.
   */
  [[nodiscard]] Wish Wanted() const { return wish_; }

  /** @brief Puts pasted text in the name being typed.
   * @param text Text; only its first line is used.
   */
  void Paste(std::string text);

  /** @brief Draws the panel.
   * @param columns Width of the screen.
   * @param rows Height of the screen.
   * @return Element to lay over the rest.
   */
  ftxui::Element Draw(int columns, int rows);

  /** @brief Reacts to a click or the wheel.
   * @param mouse Mouse event.
   */
  void Point(const ftxui::Mouse& mouse);

  /** @brief Reacts to a key.
   * @param event Key pressed.
   * @return True, as nothing behind the panel gets keys.
   */
  bool OnEvent(ftxui::Event event) override;

  /** @brief Gets the field being typed in.
   * @return Field, or `nullptr` while no name is typed.
   */
  ftxui::Component ActiveChild() override;

  /** @brief Tells that it can be focused.
   * @return True.
   */
  bool Focusable() const override { return true; }

 private:
  void Refresh();
  void Move(int step);
  void Name();
  void Accept();
  void AskToRemove();
  [[nodiscard]] const sync::Device* Chosen() const;
  void Want(Wish wish);
  void Away();
  [[nodiscard]] bool MayUpdate() const;

  bool closed_ = false;
  Wish wish_ = Wish::kNothing;
  // What is done away from home; empty if it cannot be chosen.
  std::string away_;
  // The one selected, by its identifier as the list may change.
  std::string chosen_;
  bool naming_ = false;
  // Whether removing the one selected is being asked.
  bool removing_ = false;
  // Whether leaving without telling the others is being asked, and whether how
  // it went was not told yet.
  bool anyway_ = false;
  bool leaving_ = false;
  std::string name_;
  int cursor_ = 0;
  ftxui::Component input_;
  ftxui::Component empty_;
  sync::DeviceListState state_;
  // Where things were last drawn.
  std::deque<ftxui::Box> boxes_;
  ftxui::Box phone_box_;
  ftxui::Box computer_box_;
  ftxui::Box always_box_;
  ftxui::Box update_box_;
  ftxui::Box away_box_;
  ftxui::Box close_box_;
  // Whether they get changes only while this computer is on.
  const bool shares_;
  // What disconnecting this one does.
  const std::string departure_;
  // Last, so that it stops before what it tells goes away.
  sync::DeviceList list_;
};

}  // namespace mandua
