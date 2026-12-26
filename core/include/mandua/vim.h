#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "mandua/commands.h"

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

/** @brief Command of the app that was typed, as in `:e plan`. */
struct TypedCommand {
  /** @brief The command. */
  CommandId id = CommandId::kSave;
  /** @brief What it is about; usually empty. */
  std::string argument = {};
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
  /** @brief Request for a command of the app. Closing also saves. */
  std::optional<TypedCommand> command;
  /** @brief Why nothing happened, or what did; usually empty. */
  std::string message;
};

/** @brief Finds the command of the app that Vim users call by another name.
 * @param typed What follows `:`, such as `wq` or `e name`.
 * @return The command, or nothing if there is none.
 * @throws std::invalid_argument if it cannot be done here, saying why.
 */
[[nodiscard]] std::optional<TypedCommand> CommandTyped(std::string_view typed);

/** @brief Vim key handling over a UTF-8 buffer owned by the caller.
 *
 * Keys are either one UTF-8 character or a name: `<Esc>`, `<CR>`, `<BS>`,
 * `<Del>`, `<C-r>`, `<C-d>`, `<C-u>`, `<Left>`, `<Right>`, `<Up>` or `<Down>`.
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

  /** @brief Selects in Visual mode, as dragging the pointer does.
   * @param text Whole buffer.
   * @param anchor Character where the selection starts.
   * @param cursor Character where it ends, also included.
   * @return Selection to show.
   */
  VimResult Select(std::string_view text, std::size_t anchor,
                   std::size_t cursor);

  /** @brief Gets the current mode.
   * @return Mode.
   */
  [[nodiscard]] VimMode Mode() const { return mode_; }

  /** @brief Gets what is being typed after `/`, `?` or `:`.
   * @return The whole prompt with its first character, or empty when closed.
   */
  [[nodiscard]] const std::string& Prompt() const { return prompt_; }

  /** @brief Sets how far `Ctrl+D` and `Ctrl+U` go.
   * @param lines Lines of text.
   */
  void SetHalfPage(std::size_t lines) { half_page_ = lines; }

  /** @brief Connects the `"+` register; without it, it acts as the unnamed one.
   * @param read Gets the clipboard's text.
   * @param write Replaces the clipboard's text.
   */
  void UseClipboard(std::function<std::string()> read,
                    std::function<void(const std::string&)> write) {
    read_clipboard_ = std::move(read);
    write_clipboard_ = std::move(write);
  }

  /** @brief Returns to Normal mode, keeping the register.
   *
   * Call when another note is opened or the pointer moves the cursor.
   */
  void Reset();

  /** @brief Takes over the register, last search and last change of another
   * editor.
   * @param other Editor used before.
   */
  void Inherit(const Vim& other) {
    register_ = other.register_;
    search_ = other.search_;
    change_ = other.change_;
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

  struct Register {
    std::string text;
    bool linewise = false;
  };

  struct Search {
    std::string text;
    bool forward = true;
    bool whole_word = false;
  };

  // The last change, as the keys that repeat it.
  struct Change {
    std::string keys;
    std::size_t count = 0;
    std::string inserted;
    // Size of the selection it worked on; no lines if there was none.
    std::size_t lines = 0;
    std::size_t characters = 0;
    bool linewise = false;
  };

  VimResult PromptKey(std::string_view key, std::string_view text,
                      std::size_t cursor);
  void RememberInserted(std::string_view text);

  VimMode mode_ = VimMode::kNormal;
  std::string pending_;
  std::string prompt_;
  Register register_;
  Search search_;
  Change change_;
  // Text and cursor when Insert mode started, to tell what was typed.
  std::string insert_text_;
  std::size_t insert_at_ = 0;
  std::size_t half_page_ = 10;
  std::function<std::string()> read_clipboard_;
  std::function<void(const std::string&)> write_clipboard_;
  std::string find_;
  std::size_t anchor_ = 0;
  std::size_t cursor_ = 0;
  std::size_t column_ = 0;
  std::size_t column_at_ = static_cast<std::size_t>(-1);
};

}  // namespace mandua
