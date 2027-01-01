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

  /** @brief Tells whether it was closed to add a device.
   * @return True if the code for one is wanted.
   */
  [[nodiscard]] bool WantsAnother() const { return another_; }

  /** @brief Tells whether it was closed to choose what to do away from home.
   * @return True if that is wanted.
   */
  [[nodiscard]] bool WantsAway() const { return elsewhere_; }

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
  void Another();
  void Away();

  bool closed_ = false;
  bool another_ = false;
  bool elsewhere_ = false;
  // What is done away from home; empty if it cannot be chosen.
  std::string away_;
  // The one selected, by its identifier as the list may change.
  std::string chosen_;
  bool naming_ = false;
  // Whether removing the one selected is being asked.
  bool removing_ = false;
  std::string name_;
  int cursor_ = 0;
  ftxui::Component input_;
  ftxui::Component empty_;
  sync::DeviceListState state_;
  // Where things were last drawn.
  std::deque<ftxui::Box> boxes_;
  ftxui::Box add_box_;
  ftxui::Box away_box_;
  ftxui::Box close_box_;
  // Last, so that it stops before what it tells goes away.
  sync::DeviceList list_;
};

}  // namespace mandua
