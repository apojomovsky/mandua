#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/table_form.h"

namespace mandua {

/** @brief The form that creates and edits a table: a grid, where the current
 * cell is a field. */
class TablePanel : public ftxui::ComponentBase {
 public:
  /** @brief Creates the form.
   * @param form The table to begin with.
   */
  explicit TablePanel(TableForm form);

  /** @brief Tells whether the user is done with it.
   * @return True once it can be removed.
   */
  [[nodiscard]] bool Closed() const { return closed_; }

  /** @brief Tells whether it was closed to save the table.
   * @return False if nothing is to be written.
   */
  [[nodiscard]] bool Saves() const { return saves_; }

  /** @brief Gets the table. @return With what was changed. */
  [[nodiscard]] const TableForm& Form() const { return form_; }

  /** @brief Tells which keys do something now.
   * @return One line.
   */
  [[nodiscard]] std::string Keys() const;

  /** @brief Puts pasted text in the current cell.
   * @param text Text; its line breaks become spaces.
   */
  void Paste(const std::string& text);

  /** @brief Draws the form.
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
   * @return True, as nothing behind it does.
   */
  bool OnEvent(ftxui::Event event) override;

  /** @brief Gets the field with the keyboard. @return That of the cell. */
  ftxui::Component ActiveChild() override;

  /** @brief Tells that it takes the keyboard. @return True. */
  [[nodiscard]] bool Focusable() const override { return true; }

 private:
  // A cell as it was drawn last.
  struct Drawn {
    TableForm::Spot spot;
    ftxui::Box box;
  };

  // Takes the text of the current cell, after going to it or changing it.
  void Take(bool from_start = false);
  void Write();
  void Letter(char key);
  bool Move(const ftxui::Event& event);
  void Save();
  void Leave();
  [[nodiscard]] int WidthOf(std::size_t column) const;
  [[nodiscard]] ftxui::Element CellOf(TableForm::Spot spot, int width) const;
  void ShowCurrent(const std::vector<int>& widths, int room, int rows);

  TableForm form_;
  std::string text_;
  int cursor_ = 0;
  ftxui::Component input_;
  ftxui::Component empty_;
  bool closed_ = false;
  bool saves_ = false;
  // Whether `Ctrl+T` was the last key.
  bool chord_ = false;
  // Whether the keyboard is at the button.
  bool button_ = false;
  // Whether it asks what to do with the changes.
  bool asking_ = false;
  // The first ones in sight.
  std::size_t left_ = 0;
  std::size_t top_ = 1;
  std::deque<Drawn> drawn_;
  ftxui::Box save_box_;
  ftxui::Box close_box_;
};

}  // namespace mandua
