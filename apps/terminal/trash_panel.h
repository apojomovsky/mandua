#pragma once

#include <deque>
#include <set>
#include <string>
#include <vector>

#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/diagram.h"
#include "mandua/markdown.h"
#include "mandua/trash_view.h"
#include "mandua/workspace.h"

#include "terminal/preview.h"

namespace mandua {

/** @brief The trash in the terminal app: what is in it, and each to be read. */
class TrashPanel {
 public:
  /** @brief Creates it with what is there now.
   * @param workspace Notes; must outlive it.
   * @param diagrams Draws the diagrams of notes; must outlive it.
   */
  TrashPanel(Workspace& workspace, Diagrams& diagrams);

  /** @brief Tells whether the user is done with it.
   * @return True once it can be removed.
   */
  [[nodiscard]] bool Closed() const { return closed_; }

  /** @brief Draws the list and what is selected.
   * @param columns Width of its place.
   * @return Element that takes all of it.
   */
  ftxui::Element Draw(int columns);

  /** @brief Gets what it asks or tells.
   * @return Line for below it.
   */
  [[nodiscard]] ftxui::Element Prompt() const;

  /** @brief Gets the keys that do something now.
   * @return Text for the user.
   */
  [[nodiscard]] std::string Keys() const;

  /** @brief Reacts to a key.
   * @param event Key pressed.
   */
  void OnEvent(const ftxui::Event& event);

  /** @brief Reacts to a click or the wheel.
   * @param mouse Mouse event.
   */
  void Point(const ftxui::Mouse& mouse);

  /** @brief Reads the trash again, as another program may have changed it. */
  void Refresh();

 private:
  enum class Asking { kNothing, kErase, kEmpty };

  void Search(const ftxui::Event& event);
  void Select(const std::string& id);
  void Move(int step);
  void Pick();
  void Restore();
  void Erase(const std::vector<TrashRow>& things);
  const TrashRow* Current() const;
  std::vector<TrashRow> Chosen() const;
  std::vector<TrashRow> All() const;
  std::string After(const std::vector<TrashRow>& things) const;
  void Read();

  Workspace& workspace_;
  Diagrams& diagrams_;
  std::vector<TrashRow> rows_;
  std::string chosen_;
  std::set<std::string> picked_;
  std::string query_;
  bool searching_ = false;
  Asking asking_ = Asking::kNothing;
  std::string status_;
  bool closed_ = false;
  // What is read, and how far down.
  std::vector<std::string> about_;
  std::vector<markdown::Block> blocks_;
  PreviewTargets targets_;
  int scroll_ = 0;
  // Where things were last drawn.
  std::deque<ftxui::Box> boxes_;
  ftxui::Box list_box_;
  ftxui::Box text_box_;
};

}  // namespace mandua
