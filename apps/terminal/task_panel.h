#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/task_details.h"
#include "mandua/task_form.h"

namespace mandua {

/** @brief A task that is open under its row, to change it there. It writes each
 * part when the keyboard leaves it. */
class TaskPanel : public ftxui::ComponentBase {
 public:
  /** @brief What the app does for it; all must be set. */
  struct Handlers {
    /** @brief Writes a change of the task as it was shown. Nothing is returned
     * if it could not be written, and then it stays typed. */
    std::function<std::optional<DetailOutcome>(const TaskDetails&,
                                               const DetailChange&)>
        change;
    /** @brief The task is not there any more; takes what was typed. */
    std::function<void(const std::string&)> gone;
    /** @brief Its date is to be changed. */
    std::function<void()> date;
    /** @brief Its note is to be opened. */
    std::function<void()> note;
    /** @brief The last change is to be undone. */
    std::function<void()> undo;
    /** @brief The user is done with it. */
    std::function<void()> close;
  };

  /** @brief Opens a task.
   * @param task The task.
   * @param handlers What the app does for it.
   */
  TaskPanel(TaskDetails task, Handlers handlers);

  /** @brief Shows the task as it is now, unless something is being typed.
   * @param task The task.
   * @param date When it is due, to show it; may be empty.
   */
  void Update(TaskDetails task, std::string date);

  /** @brief Writes what was typed and is not written yet.
   * @return False if something is left to be chosen or could not be written.
   */
  bool Commit();

  /** @brief Tells whether it is writing right now. @return True meanwhile. */
  [[nodiscard]] bool Busy() const { return busy_; }

  /** @brief Gets the task as it was last read. @return All of its parts. */
  [[nodiscard]] const TaskDetails& Seen() const { return form_.Seen(); }

  /** @brief Gets what is typed and not written. @return Empty if nothing. */
  [[nodiscard]] std::string Unsaved() const;

  /** @brief Tells which keys do something now. @return One line. */
  [[nodiscard]] std::string Keys() const;

  /** @brief Puts pasted text in the current field.
   * @param text Text; only the note keeps its line breaks.
   */
  void Paste(const std::string& text);

  /** @brief Draws it.
   * @param columns Width that it has.
   * @return Element, which is as high as it needs.
   */
  ftxui::Element Draw(int columns);

  /** @brief Reacts to a click.
   * @param mouse Mouse event.
   */
  void Point(const ftxui::Mouse& mouse);

  /** @brief Reacts to a key.
   * @param event Key pressed.
   * @return True, as nothing behind it does.
   */
  bool OnEvent(ftxui::Event event) override;

  /** @brief Gets the field with the keyboard. @return None on a button. */
  ftxui::Component ActiveChild() override;

  /** @brief Tells that it takes the keyboard. @return True. */
  [[nodiscard]] bool Focusable() const override { return true; }

 private:
  enum class Part {
    kMine,
    kOther,
    kText,
    kNote,
    kTick,
    kStep,
    kAdd,
    kDate,
    kOpen,
    kClose
  };

  // Where the keyboard may be.
  struct Spot {
    Part part = Part::kText;
    std::size_t step = 0;

    bool operator==(const Spot& other) const = default;
  };

  struct Drawn {
    Spot spot;
    ftxui::Box box;
  };

  [[nodiscard]] std::vector<Spot> Spots() const;
  // The field of a place, or null if it has none.
  [[nodiscard]] std::string* FieldOf(Spot spot);
  void GoTo(Spot spot);
  // Shows the text of the field again, after it changed.
  void Take();
  void Step(int delta);
  void Accept();
  bool Write(const DetailChange& change);
  void Choose(bool mine);
  void Tick(std::size_t step);
  ftxui::Element Field(Spot spot, int width, const std::string& hint);
  ftxui::Element Button(Spot spot, const std::string& label);
  ftxui::Element Mark(Spot spot, ftxui::Element element);

  Handlers handlers_;
  TaskForm form_;
  std::string date_;
  Spot at_;
  std::string text_;
  int cursor_ = 0;
  bool multiline_ = false;
  ftxui::Component input_;
  ftxui::Component empty_;
  bool busy_ = false;
  std::deque<Drawn> drawn_;
};

}  // namespace mandua
