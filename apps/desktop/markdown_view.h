#pragma once

#include <wx/bitmap.h>
#include <wx/html/htmlwin.h>
#include <wx/image.h>

#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "mandua/settings.h"

#include "desktop/page.h"
#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief Loads an image of a note.
 * @param root Notes directory.
 * @param id Note that shows it.
 * @param source Address as written.
 * @return Image, or an invalid one if it is not a picture inside the notes.
 */
wxImage LinkedImage(const std::filesystem::path& root, const std::string& id,
                    std::string_view source);

/** @brief A note shown as formatted text. */
class MarkdownView : public wxHtmlWindow {
 public:
  /** @brief Creates an empty view.
   * @param parent Owning window, which scrolls it.
   * @param root Notes directory, which images must be inside.
   * @param settings Preferences; must outlive the view.
   */
  MarkdownView(SmoothView* parent, std::filesystem::path root,
               const Settings& settings);

  /** @brief Changes where images are, for the next page.
   * @param root Folder that images must be inside.
   */
  void SetRoot(std::filesystem::path root) {
    if (root != root_) shown_.clear();
    root_ = std::move(root);
  }

  /** @brief Shows a note, keeping the scroll position if it is the same one.
   * @param id Note identifier.
   * @param source Markdown to show.
   * @param above Room above it, in pixels.
   */
  void Render(const std::string& id, const std::string& source, int above);

  /** @brief Tells which wiki links lead to no note, for the next Render.
   * @param targets Their targets, as Workspace::MissingLinks gives them.
   */
  void SetMissing(std::set<std::string> targets) {
    missing_ = std::move(targets);
  }

  /** @brief Gets where the blocks of the note are.
   * @return Bytes of the note and their pixels from its start, both rising,
   * with its start and end.
   */
  [[nodiscard]] std::vector<std::pair<std::size_t, int>> Places() const;

  /** @brief Sets what happens when a link is clicked.
   * @param follow Receives the target as written.
   */
  void OnFollow(std::function<void(const std::string&)> follow) {
    follow_ = std::move(follow);
  }

  /** @cond */
  void OnLinkClicked(const wxHtmlLinkInfo& link) override;
  void OnCellMouseHover(wxHtmlCell* cell, wxCoord x, wxCoord y) override;
  /** @endcond */

 private:
  void Refill(int above);
  int Column() const;

  SmoothView* scroller_;
  std::filesystem::path root_;
  const Settings& settings_;
  std::function<void(const std::string&)> follow_;
  std::set<std::string> missing_;
  std::string id_;
  std::string source_;
  // In the order of the note, with invalid pictures for broken ones.
  std::vector<std::string> diagrams_;
  std::vector<wxBitmap> pictures_;
  // Everything that affects the page, to leave it alone when nothing changed.
  std::string shown_;
  int column_ = 0;
  int above_ = 0;
  int below_ = 0;
  // Owned by the viewer.
  PageParser* page_;
};

}  // namespace mandua::gui
