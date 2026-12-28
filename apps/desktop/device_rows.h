#pragma once

#include <wx/dc.h>
#include <wx/scrolwin.h>

#include <functional>
#include <string>
#include <vector>

#include "mandua/sync/devices.h"

namespace mandua::gui {

/** @brief A list of devices, each with its drawing and a way to name it. */
class DeviceRows : public wxScrolledCanvas {
 public:
  /** @brief Creates an empty list.
   * @param parent Owning window.
   * @param rename Called to name a device.
   */
  DeviceRows(wxWindow* parent,
             std::function<void(const sync::Device& device)> rename);

  /** @brief Replaces the devices, keeping the one that is selected.
   * @param devices What to list.
   * @param can_rename Whether they can be named now.
   */
  void Show(std::vector<sync::Device> devices, bool can_rename);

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
  void Rename(int row);
  // Where the word to click is, within a row.
  wxRect Button(const wxRect& row) const;
  int RowAt(int y) const;
  wxRect RowArea(int row) const;

  std::function<void(const sync::Device&)> rename_;
  std::vector<sync::Device> devices_;
  bool can_rename_ = false;
  int selected_ = 0;
  // The row whose word to click has the pointer, or none.
  int pointed_ = -1;
};

}  // namespace mandua::gui
