#pragma once

#include <wx/dc.h>
#include <wx/scrolwin.h>

#include <functional>
#include <string>
#include <vector>

#include "mandua/sync/devices.h"

namespace mandua::gui {

/** @brief A list of devices, each with its drawing and ways to name it and to
 * remove it. */
class DeviceRows : public wxScrolledCanvas {
 public:
  /** @brief Creates an empty list.
   * @param parent Owning window.
   * @param rename Called to name a device.
   * @param remove Called to remove one that is not this.
   */
  DeviceRows(wxWindow* parent,
             std::function<void(const sync::Device& device)> rename,
             std::function<void(const sync::Device& device)> remove);

  /** @brief Replaces the devices, keeping the one that is selected.
   * @param devices What to list.
   * @param can_change Whether they can be named and removed now.
   * @param can_leave Whether this device can be disconnected now.
   */
  void Show(std::vector<sync::Device> devices, bool can_change, bool can_leave);

  /** @brief Gets how high it is with some devices.
   * @param count How many are in sight; may have a fraction.
   * @return Height in pixels.
   */
  [[nodiscard]] int HeightOf(double count) const;

  /** @brief Tells that the keyboard can be here.
   * @return True.
   */
  bool AcceptsFocus() const override { return true; }

  using wxScrolledCanvas::Show;

 private:
  void Paint();
  void DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const;
  void HandleKey(wxKeyEvent& event);
  void Point(const wxPoint& at);
  void Select(int row);
  // The words to click of a row.
  enum class Word { kNone, kRename, kRemove };
  void Press(int row, Word word);
  static wxString RemovalWord(const sync::Device& device);
  [[nodiscard]] bool Can(int row, Word word) const;
  wxRect Button(int row, Word word) const;
  Word WordAt(int row, const wxPoint& at) const;
  int RowAt(int y) const;
  wxRect RowArea(int row) const;

  std::function<void(const sync::Device&)> rename_;
  std::function<void(const sync::Device&)> remove_;
  std::vector<sync::Device> devices_;
  bool can_change_ = false;
  bool can_leave_ = false;
  int selected_ = 0;
  // The word that has the pointer, and its row.
  int pointed_ = -1;
  Word word_ = Word::kNone;
};

}  // namespace mandua::gui
