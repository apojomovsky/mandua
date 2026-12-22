#include "tui/tui.h"

#include <algorithm>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Event;

const auto kAccent = ftxui::Color::RGB(167, 139, 250);
const auto kMuted = ftxui::Color::RGB(130, 130, 145);
constexpr std::string_view kTab = "⇥";

// The terminal interprets control bytes, so they never reach the screen.
std::string Printable(std::string text) {
  for (char& c : text) {
    if ((static_cast<unsigned char>(c) < 0x20 && c != '\n') || c == 0x7f) {
      c = ' ';
    }
  }
  return text;
}

// An editable form of a note that converts back to the exact original bytes.
struct Buffer {
  std::string text;
  bool crlf = false;
  bool read_only = false;
};

Buffer Decode(std::string_view raw) {
  Buffer buffer;
  const auto lines = std::count(raw.begin(), raw.end(), '\n');
  std::size_t pairs = 0;
  for (auto at = raw.find("\r\n"); at != std::string_view::npos;
       at = raw.find("\r\n", at + 2)) {
    ++pairs;
  }
  buffer.crlf = lines > 0 && pairs == static_cast<std::size_t>(lines);
  buffer.read_only = raw.find(kTab) != std::string_view::npos;
  for (std::size_t i = 0; i < raw.size(); ++i) {
    const char c = raw[i];
    if (c == '\r' && buffer.crlf && i + 1 < raw.size() && raw[i + 1] == '\n') {
      continue;
    }
    if (c == '\t') {
      buffer.text += kTab;
      continue;
    }
    if ((static_cast<unsigned char>(c) < 0x20 && c != '\n') || c == 0x7f) {
      buffer.read_only = true;
    }
    buffer.text += c;
  }
  if (buffer.read_only) buffer.text = Printable(std::move(buffer.text));
  return buffer;
}

std::string Encode(const Buffer& buffer) {
  std::string raw;
  const std::string_view text = buffer.text;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text.substr(i, kTab.size()) == kTab) {
      raw += '\t';
      i += kTab.size() - 1;
      continue;
    }
    if (text[i] == '\n' && buffer.crlf) raw += '\r';
    raw += text[i];
  }
  return raw;
}

enum class Mode { kList, kSearch, kEditor, kNew, kDelete };

class Tui : public ftxui::ComponentBase {
 public:
  Tui(Workspace& workspace, std::function<void()> quit)
      : workspace_(workspace), quit_(std::move(quit)) {
    ftxui::InputOption editor;
    editor.multiline = true;
    editor.cursor_position = &cursor_;
    editor.transform = [](ftxui::InputState state) {
      return state.element;
    };
    ftxui::InputOption line = editor;
    line.multiline = false;
    line.cursor_position = &line_cursor_;
    editor_ = ftxui::Input(&buffer_.text, editor);
    search_ = ftxui::Input(&query_, line);
    name_ = ftxui::Input(&name_text_, line);
    Add(ftxui::Container::Vertical({editor_, search_, name_}));
    Guard([this] {
      Reload();
    });
  }

  ftxui::Component ActiveChild() override {
    if (mode_ == Mode::kEditor) return editor_;
    if (mode_ == Mode::kSearch) return search_;
    if (mode_ == Mode::kNew) return name_;
    return nullptr;
  }

  bool Focusable() const override { return true; }

  Element OnRender() override {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Elements rows;
    std::vector<std::string_view> folders;
    // Only rows that can be on screen are built, so that typing stays fast
    // however many notes there are.
    const auto height = static_cast<std::size_t>(Terminal::Size().dimy);
    const std::size_t first = selected_ > height ? selected_ - height : 0;
    const std::size_t last = std::min(notes_.size(), selected_ + height);
    for (std::size_t i = first; i < last; ++i) {
      std::string_view name = notes_[i];
      std::size_t depth = 0;
      for (auto end = name.find('/'); end != std::string_view::npos;
           end = name.find('/'), ++depth) {
        const auto folder = name.substr(0, end);
        if (depth >= folders.size() || folders[depth] != folder) {
          folders.resize(depth);
          folders.push_back(folder);
          rows.push_back(text(std::string(1 + 2 * depth, ' ') + "▾ " +
                              std::string(folder)) |
                         color(kMuted));
        }
        name.remove_prefix(end + 1);
      }
      folders.resize(depth);
      auto row = text(std::string(1 + 2 * depth, ' ') + std::string(name));
      if (i == selected_) row = row | bold | color(kAccent) | inverted | focus;
      rows.push_back(std::move(row));
    }
    if (rows.empty()) {
      rows.push_back(text(query_.empty() ? " No notes yet. Press n."
                                         : " No matching notes") |
                     color(kMuted));
    }
    Element top = text(" Notes") | bold;
    if (mode_ == Mode::kSearch || !query_.empty()) {
      top = hbox({text(" / ") | color(kAccent), search_->Render() | flex});
    }
    auto sidebar = vbox({top, separator(), vbox(std::move(rows)) | yframe}) |
                   size(WIDTH, EQUAL, 30);
    Element body = open_.empty() ? text("Press n to write your first note") |
                                       color(kMuted) | center
                                 : editor_->Render();
    auto main =
        vbox({text(" " + open_ + (Dirty() ? "  ●" : "")) | color(kMuted),
              separator(), body | flex});

    Element prompt = text(" " + Printable(status_)) | color(kAccent);
    std::string keys = "↑↓ select  ⏎ edit  n new  / search  d delete  q quit";
    if (mode_ == Mode::kEditor) {
      keys =
          "Esc back  Ctrl+S save  Ctrl+N new  Ctrl+F search  "
          "Ctrl+Q quit";
    } else if (mode_ == Mode::kSearch) {
      keys = "type to filter  ↑↓ select  ⏎ keep  Esc clear";
    } else if (mode_ == Mode::kNew) {
      prompt = hbox({text(" New note (folder/name): ") | color(kAccent),
                     name_->Render() | flex, text(status_)});
      keys = "⏎ create  Esc cancel";
    } else if (mode_ == Mode::kDelete) {
      prompt = text(" Move " + open_ + " to trash? (y/N)") | bold;
      keys = "y confirm  any other key cancels";
    }
    return vbox({hbox({text(" Mandu'a ") | bold | color(kAccent),
                       text("your second brain") | color(kMuted)}),
                 separator(), hbox({sidebar, separator(), main | flex}) | flex,
                 separator(), prompt, text(" " + keys) | color(kMuted)}) |
           border;
  }

  bool OnEvent(Event event) override {
    if (event.is_mouse()) return false;
    Guard([&] {
      Handle(std::move(event));
    });
    return true;
  }

 private:
  void Handle(Event event) {
    if (event == Event::CtrlQ || event == Event::CtrlC) return Quit();
    if (event == Event::Custom) return;
    quit_armed_ = false;
    if (mode_ == Mode::kDelete) {
      mode_ = Mode::kList;
      if (event == Event::Character('y') && workspace_.Trash(open_)) {
        status_ = "Moved to .trash: " + open_;
        open_.clear();
        Reload();
      }
      return;
    }
    if (mode_ == Mode::kNew) return HandleName(std::move(event));
    if (event == Event::CtrlN) return StartNew();
    if (event == Event::CtrlF) return StartSearch();
    if (mode_ == Mode::kSearch) return HandleSearch(std::move(event));
    if (mode_ == Mode::kEditor) return HandleEditor(std::move(event));
    HandleList(event);
  }

  void HandleList(const Event& event) {
    status_.clear();
    if (event == Event::ArrowUp || event == Event::Character('k')) {
      Move(-1);
    } else if (event == Event::ArrowDown || event == Event::Character('j')) {
      Move(1);
    } else if (event == Event::Return && !open_.empty()) {
      Open(open_);
      mode_ = Mode::kEditor;
      if (buffer_.read_only) status_ = "Read-only: has control characters";
    } else if (event == Event::Character('n')) {
      StartNew();
    } else if (event == Event::Character('/')) {
      StartSearch();
    } else if (event == Event::Character('d') && !open_.empty()) {
      mode_ = Mode::kDelete;
    } else if (event == Event::Character('q')) {
      Quit();
    } else if (event == Event::Escape && !query_.empty()) {
      query_.clear();
      Reload();
    }
  }

  void HandleEditor(Event event) {
    if (event == Event::CtrlS) {
      Save();
    } else if (event == Event::Escape) {
      if (Save()) {
        mode_ = Mode::kList;
        Reload();
      }
    } else if (!buffer_.read_only ||
               !(event.is_character() || event == Event::Return ||
                 event == Event::Backspace || event == Event::Delete)) {
      if (event == Event::Tab) event = Event::Character(std::string(kTab));
      editor_->OnEvent(event);
    }
  }

  void HandleSearch(Event event) {
    if (event == Event::ArrowUp) {
      Move(-1);
    } else if (event == Event::ArrowDown) {
      Move(1);
    } else if (event == Event::Return) {
      mode_ = Mode::kList;
    } else if (event == Event::Escape) {
      mode_ = Mode::kList;
      query_.clear();
      Reload();
    } else {
      search_->OnEvent(std::move(event));
      Reload();
    }
  }

  void HandleName(Event event) {
    if (event == Event::Escape) {
      mode_ = Mode::kList;
      status_.clear();
    } else if (event == Event::Return) {
      const auto id = workspace_.Create(name_text_);
      query_.clear();
      open_ = id;
      Reload();
      Open(id);
      cursor_ = static_cast<int>(buffer_.text.size());
      mode_ = Mode::kEditor;
      status_ = "Created " + id;
    } else {
      name_->OnEvent(std::move(event));
    }
  }

  void StartNew() {
    if (!Save()) return;
    mode_ = Mode::kNew;
    name_text_.clear();
    status_.clear();
    line_cursor_ = 0;
  }

  void StartSearch() {
    if (!Save()) return;
    mode_ = Mode::kSearch;
    workspace_.InvalidateIndex();
    line_cursor_ = static_cast<int>(query_.size());
    Reload();
  }

  void Quit() {
    if (Save() || quit_armed_) return quit_();
    quit_armed_ = true;
    status_ += " - Ctrl+Q again discards your edits";
  }

  bool Dirty() const { return !open_.empty() && buffer_.text != saved_; }

  bool Save() {
    if (!Dirty()) return true;
    try {
      const auto result = workspace_.Save(open_, original_, Encode(buffer_));
      open_ = result.id;
      original_ = Encode(buffer_);
      saved_ = buffer_.text;
      status_ = result.conflict
                    ? "Changed on disk! Your version is in " + result.id
                    : "Saved " + result.id;
      return true;
    } catch (const std::exception& error) {
      status_ = std::string("Save failed: ") + error.what();
      return false;
    }
  }

  void Open(const std::string& id) {
    const auto contents = workspace_.Read(id).value_or("");
    open_ = id;
    original_ = contents;
    buffer_ = Decode(contents);
    saved_ = buffer_.text;
    cursor_ = 0;
  }

  // Only called while the buffer is saved, so reopening cannot lose edits.
  void Reload() {
    notes_ = workspace_.Notes(query_);
    const auto found = std::find(notes_.begin(), notes_.end(), open_);
    selected_ = found == notes_.end()
                    ? 0
                    : static_cast<std::size_t>(found - notes_.begin());
    if (notes_.empty()) {
      open_.clear();
      buffer_ = {};
      saved_.clear();
    } else {
      Open(notes_[selected_]);
    }
  }

  void Move(int delta) {
    if (notes_.empty()) return;
    const auto size = static_cast<int>(notes_.size());
    selected_ = static_cast<std::size_t>(
        std::clamp(static_cast<int>(selected_) + delta, 0, size - 1));
    Open(notes_[selected_]);
  }

  template <typename Action>
  void Guard(Action action) {
    try {
      action();
    } catch (const std::exception& error) {
      status_ = error.what();
    }
  }

  Workspace& workspace_;
  std::function<void()> quit_;
  ftxui::Component editor_;
  ftxui::Component search_;
  ftxui::Component name_;
  std::vector<std::string> notes_;
  std::size_t selected_ = 0;
  Mode mode_ = Mode::kList;
  std::string open_;
  std::string original_;
  std::string saved_;
  Buffer buffer_;
  std::string query_;
  std::string name_text_;
  std::string status_;
  int cursor_ = 0;
  int line_cursor_ = 0;
  bool quit_armed_ = false;
};

}  // namespace

ftxui::Component MakeTui(Workspace& workspace, std::function<void()> quit) {
  return ftxui::Make<Tui>(workspace, std::move(quit));
}

}  // namespace mandua
