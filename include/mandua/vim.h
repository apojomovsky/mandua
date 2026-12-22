#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace mandua {

/** @brief Modal editing state. */
enum class VimMode { kNormal, kInsert, kVisual, kVisualLine };

/** @brief Replacement of one byte range of the edited text. */
struct TextEdit {
  /** @brief First replaced byte. */
  std::size_t begin = 0;
  /** @brief One past the last replaced byte. */
  std::size_t end = 0;
  /** @brief Bytes that take their place. */
  std::string text;
};

/** @brief What the editor must do after a key. */
struct VimResult {
  /** @brief Request for the editor's own undo history. */
  enum class History { kNone, kUndo, kRedo };

  /** @brief False if the editor should process the key itself. */
  bool handled = false;
  /** @brief Change to apply before moving the cursor. */
  std::optional<TextEdit> edit;
  /** @brief Cursor byte offset after the edit. */
  std::size_t cursor = 0;
  /** @brief First byte of the selection; equals the end when nothing is. */
  std::size_t selection_begin = 0;
  /** @brief One past the last selected byte. */
  std::size_t selection_end = 0;
  /** @brief Undo or redo request. */
  History history = History::kNone;
};

/** @brief Vim key handling over a UTF-8 buffer owned by the caller.
 *
 * Keys are either one UTF-8 character or a name: `<Esc>`, `<CR>`, `<BS>`,
 * `<C-r>`, `<Left>`, `<Right>`, `<Up>` or `<Down>`.
 */
class Vim {
 public:
  /** @brief Processes one key.
   * @param key Key pressed.
   * @param text Whole buffer.
   * @param cursor Cursor byte offset; ignored while selecting.
   * @return Changes to make.
   */
  VimResult Key(std::string_view key, std::string_view text,
                std::size_t cursor);

  /** @brief Gets the current mode.
   * @return Mode.
   */
  [[nodiscard]] VimMode Mode() const { return mode_; }

  /** @brief Returns to Normal mode, keeping the register.
   *
   * Call when another note is opened or the pointer moves the cursor.
   */
  void Reset();

  /** @brief Takes over the unnamed register of another editor.
   * @param other Source of the register.
   */
  void TakeRegister(const Vim& other) {
    register_ = other.register_;
    register_linewise_ = other.register_linewise_;
  }

  /** @brief Gets where a Normal mode cursor may rest.
   * @param text Whole buffer.
   * @param cursor Wanted byte offset.
   * @return Nearest allowed offset.
   */
  [[nodiscard]] static std::size_t Rest(std::string_view text,
                                        std::size_t cursor);

 private:
  friend class VimCommand;

  VimMode mode_ = VimMode::kNormal;
  std::string pending_;
  std::string register_;
  bool register_linewise_ = false;
  std::string find_;
  std::size_t anchor_ = 0;
  std::size_t cursor_ = 0;
  std::size_t column_ = 0;
  std::size_t column_at_ = static_cast<std::size_t>(-1);
};

}  // namespace mandua
