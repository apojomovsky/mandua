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
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>

#include "mandua/markdown.h"
#include "mandua/settings.h"
#include "mandua/vim.h"
#include "mandua/wiki_links.h"
#include "tui/preview.h"

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Event;

const auto kAccent = ftxui::Color::RGB(167, 139, 250);
const auto kMuted = ftxui::Color::RGB(130, 130, 145);
constexpr std::string_view kTab = "⇥";
constexpr std::size_t kUndoLimit = 100;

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

enum class Mode { kList, kSearch, kEditor, kNew, kDelete, kLinks };

// Terminals send this byte for Ctrl+].
const Event kFollow = Event::Special("\x1d");

// One row of the links of a note.
struct LinkRow {
  std::string label;
  std::string target;
  bool backlink = false;
};

class Tui : public ftxui::ComponentBase {
 public:
  Tui(Workspace& workspace, std::function<void()> quit, TuiSync sync,
      std::function<void(const std::string&)> copy)
      : workspace_(workspace),
        quit_(std::move(quit)),
        sync_(std::move(sync)),
        copy_(std::move(copy)),
        settings_(LoadSettings(workspace.Root())) {
    vim_.UseClipboard(
        [this] {
          return clipboard_;
        },
        [this](const std::string& text) {
          clipboard_ = text;
          if (copy_) copy_(Encode({text, false, false}));
        });
    ftxui::InputOption editor;
    editor.multiline = true;
    editor.cursor_position = &cursor_;
    editor.insert = &insert_cursor_;
    editor.transform = [](ftxui::InputState state) {
      return state.element;
    };
    ftxui::InputOption line = editor;
    line.multiline = false;
    line.insert = true;
    line.cursor_position = &line_cursor_;
    editor_ = ftxui::Input(&buffer_.text, editor);
    search_ = ftxui::Input(&query_, line);
    name_ = ftxui::Input(&name_text_, line);
    // Direct children, as FTXUI shows the cursor only in a component that is
    // the active child of every one above it.
    selection_ = ftxui::Renderer([this] {
      return SelectionView();
    });
    // FTXUI shows no cursor in an empty field, so this takes its place.
    empty_ = ftxui::Renderer([this] {
      const bool block = mode_ == Mode::kEditor && !insert_cursor_;
      auto cursor = ftxui::text(" ") | (block ? ftxui::focusCursorBlockBlinking
                                              : ftxui::focusCursorBarBlinking);
      return ftxui::vbox({ftxui::hbox({cursor, ftxui::filler()})});
    });
    for (const auto& part : {editor_, selection_, empty_, search_, name_}) {
      Add(part);
    }
    Guard([this] {
      Reload();
    });
  }

  ftxui::Component ActiveChild() override {
    if (mode_ == Mode::kEditor) {
      if (buffer_.text.empty()) return empty_;
      return Selecting() ? selection_ : editor_;
    }
    if (mode_ == Mode::kSearch) return query_.empty() ? empty_ : search_;
    if (mode_ == Mode::kNew) return name_text_.empty() ? empty_ : name_;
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
      auto search = mode_ == Mode::kSearch ? Field(search_) : search_->Render();
      top = hbox({text(" / ") | color(kAccent), search | flex});
    }
    auto sidebar = vbox({top, separator(), vbox(std::move(rows)) | yframe}) |
                   size(WIDTH, EQUAL, 30);
    Element body =
        text("Press n to write your first note") | color(kMuted) | center;
    if (!open_.empty()) {
      if (mode_ == Mode::kLinks) {
        body = LinksView();
      } else if (Selecting()) {
        body = selection_->Render();
      } else if (preview_ && mode_ != Mode::kEditor) {
        body = PreviewView();
      } else {
        body = mode_ == Mode::kEditor ? Field(editor_) : editor_->Render();
      }
    }
    auto main =
        vbox({text(" " + open_ + (Dirty() ? "  ●" : "")) | color(kMuted),
              separator(), body | flex});

    Element prompt = text(" " + Printable(status_)) | color(kAccent);
    std::string keys =
        "↑↓ select  ⏎ edit  n new  / search  d delete  p preview  l links  "
        ", vim  q quit";
    if (sync_.status && !sync_.status().empty()) keys += "  s sync";
    if (preview_ && mode_ == Mode::kList) {
      keys = "p source  PgUp/PgDn scroll  ↑↓ select  ⏎ edit  q quit";
    }
    if (mode_ == Mode::kEditor) {
      keys =
          "Esc back  Ctrl+S save  Ctrl+] follow link  Ctrl+N new  "
          "Ctrl+F search  Ctrl+Q quit";
      if (settings_.vim_mode) {
        prompt =
            hbox({text(" " + std::string(ModeName()) + "  ") | bold, prompt});
        if (!vim_.Prompt().empty()) {
          prompt = hbox({text(" " + vim_.Prompt()), text(" ") | inverted});
        }
      }
    } else if (mode_ == Mode::kLinks) {
      keys = "↑↓ select  ⏎ open  Esc back";
    } else if (mode_ == Mode::kSearch) {
      keys = "type to filter  ↑↓ select  ⏎ keep  Esc clear";
    } else if (mode_ == Mode::kNew) {
      prompt = hbox({text(" New note (folder/name): ") | color(kAccent),
                     Field(name_) | flex, text(status_)});
      keys = "⏎ create  Esc cancel";
    } else if (mode_ == Mode::kDelete) {
      prompt = text(" Move " + open_ + " to trash? (y/N)") | bold;
      keys = "y confirm  any other key cancels";
    }
    return vbox({hbox({text(" Mandu'a ") | bold | color(kAccent),
                       text("your second brain") | color(kMuted), filler(),
                       text(sync_.status ? Printable(sync_.status()) + " "
                                         : std::string()) |
                           color(kMuted)}),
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
    if (event == NotesChangedEvent()) return ShowChanges();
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
    if (mode_ == Mode::kLinks) return HandleLinks(event);
    HandleList(event);
  }

  void ShowLinks() {
    workspace_.InvalidateIndex();
    links_.clear();
    link_ = 0;
    for (const auto& link : workspace_.Backlinks(open_)) {
      links_.push_back({link.id + ": " + link.text, link.id, true});
    }
    for (const auto& link : workspace_.Links(open_)) {
      links_.push_back({link.target + (link.id ? "" : "  (new)"), link.target});
    }
    mode_ = Mode::kLinks;
  }

  void HandleLinks(const Event& event) {
    const std::size_t count = links_.size();
    if (event == Event::Escape || event == Event::Character('q')) {
      mode_ = Mode::kList;
    } else if (event == Event::ArrowUp || event == Event::Character('k')) {
      if (link_ > 0) --link_;
    } else if (event == Event::ArrowDown || event == Event::Character('j')) {
      if (link_ + 1 < count) ++link_;
    } else if (event == Event::Return && link_ < count) {
      Follow(links_[link_].target);
    }
  }

  // Opens the linked note for editing, creating it if there is none.
  void Follow(const std::string& target) {
    if (!Save()) return;
    const auto id = workspace_.OpenLink(open_, target);
    query_.clear();
    open_ = id;
    scroll_ = 0;
    Reload();
    mode_ = Mode::kEditor;
    status_ = buffer_.read_only ? "Read-only: has control characters"
                                : "Opened " + id;
  }

  void FollowAtCursor() {
    const auto cursor = static_cast<std::size_t>(cursor_);
    for (const auto& link : FindWikiLinks(buffer_.text)) {
      if (cursor >= link.begin && cursor < link.end) return Follow(link.target);
    }
    status_ = "No link at the cursor";
  }

  Element LinksView() const {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Elements rows;
    for (const bool backlinks : {true, false}) {
      rows.push_back(text(backlinks ? " Linked from" : " Links to") | bold);
      const auto before = rows.size();
      for (std::size_t i = 0; i < links_.size(); ++i) {
        if (links_[i].backlink != backlinks) continue;
        auto row = text("   " + Printable(links_[i].label));
        if (i == link_) row = row | color(kAccent) | inverted | focus;
        rows.push_back(std::move(row));
      }
      if (rows.size() == before) {
        rows.push_back(text("   Nothing") | color(kMuted));
      }
      rows.push_back(text(""));
    }
    return vbox(std::move(rows)) | yframe;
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
    } else if (event == Event::Character('p') && !open_.empty()) {
      preview_ = !preview_;
      scroll_ = 0;
    } else if (event == Event::PageDown && preview_) {
      // The end marker is drawn only once the last line is on screen.
      if (end_box_.y_min > end_box_.y_max) scroll_ += PageStep();
    } else if (event == Event::PageUp && preview_) {
      scroll_ = std::max(0, scroll_ - PageStep());
    } else if (event == Event::Character('l') && !open_.empty()) {
      ShowLinks();
    } else if (event == Event::Character('s') && sync_.request) {
      sync_.request();
    } else if (event == Event::Character(',')) {
      settings_.vim_mode = !settings_.vim_mode;
      SaveSettings(workspace_.Root(), settings_);
      status_ = settings_.vim_mode ? "Vim mode on" : "Vim mode off";
    } else if (event == Event::Character('q')) {
      Quit();
    } else if (event == Event::Escape && !query_.empty()) {
      query_.clear();
      Reload();
    }
  }

  // Unsaved edits are left alone; saving them makes a conflict copy if needed.
  void ShowChanges() {
    workspace_.InvalidateIndex();
    if (Dirty()) return;
    // The listed links may no longer be right.
    if (mode_ == Mode::kLinks) mode_ = Mode::kList;
    if (mode_ == Mode::kList || mode_ == Mode::kSearch) return Reload();
    const int cursor = cursor_;
    const auto contents = workspace_.Read(open_);
    notes_ = workspace_.Notes(query_);
    const auto found = std::find(notes_.begin(), notes_.end(), open_);
    selected_ = found == notes_.end()
                    ? 0
                    : static_cast<std::size_t>(found - notes_.begin());
    if (mode_ != Mode::kEditor) return;
    if (!contents) {
      status_ = "Removed elsewhere: " + open_;
      mode_ = Mode::kList;
      Reload();
    } else if (*contents != original_) {
      Open(open_);
      cursor_ = std::min(cursor, static_cast<int>(buffer_.text.size()));
    }
  }

  void HandleEditor(Event event) {
    if (event == kFollow) {
      FollowAtCursor();
    } else if (event == Event::CtrlS) {
      Save();
    } else if (settings_.vim_mode && HandleVim(event)) {
      return;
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

  // Returns false for events the editor or the application should handle.
  bool HandleVim(const Event& event) {
    std::string key;
    if (event == Event::CtrlD) {
      key = "<C-d>";
    } else if (event == Event::CtrlU) {
      key = "<C-u>";
    } else if (event == Event::Escape) {
      key = "<Esc>";
    } else if (event == Event::Return) {
      key = "<CR>";
    } else if (event == Event::Backspace) {
      key = "<BS>";
    } else if (event == Event::ArrowLeft) {
      key = "<Left>";
    } else if (event == Event::ArrowRight) {
      key = "<Right>";
    } else if (event == Event::ArrowUp) {
      key = "<Up>";
    } else if (event == Event::ArrowDown) {
      key = "<Down>";
    } else if (event == Event::CtrlR) {
      key = "<C-r>";
    } else if (event == Event::Delete) {
      key = "<Del>";
    } else if (event.is_character()) {
      key = event.character();
    }
    const VimMode before = vim_.Mode();
    if (before == VimMode::kInsert && key != "<Esc>") return false;
    // Tab would otherwise type into the note outside Insert mode.
    if (key.empty()) return event == Event::Tab;
    // Without the frame, the title and the lines below the note.
    const int rows = std::max(2, ftxui::Terminal::Size().dimy - 9);
    vim_.SetHalfPage(static_cast<std::size_t>(rows) / 2);
    const auto result =
        vim_.Key(key, buffer_.text, static_cast<std::size_t>(cursor_));
    if (!result.handled) return false;
    status_ = result.message;
    const bool inserting = vim_.Mode() == VimMode::kInsert;
    SyncCursorShape();
    if (buffer_.read_only && (result.edit || inserting)) {
      vim_.Reset();
      SyncCursorShape();
      status_ = "Read-only: has control characters";
      return true;
    }
    // One snapshot covers a command, or a whole stay in Insert mode.
    if (before != VimMode::kInsert && (result.edit || inserting)) {
      undo_.push_back({buffer_.text, cursor_});
      if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
      redo_.clear();
    }
    cursor_ = static_cast<int>(result.cursor);
    selection_begin_ = result.selection_begin;
    selection_end_ = result.selection_end;
    if (result.edit) {
      buffer_.text.replace(result.edit->begin,
                           result.edit->end - result.edit->begin,
                           result.edit->text);
    }
    if (result.history == VimResult::History::kUndo) Restore(undo_, redo_);
    if (result.history == VimResult::History::kRedo) Restore(redo_, undo_);
    // Insert mode left without typing anything is not worth undoing.
    if (before == VimMode::kInsert && !undo_.empty() &&
        undo_.back().text == buffer_.text) {
      undo_.pop_back();
    }
    if (result.action != VimResult::Action::kNone && Save() &&
        result.action == VimResult::Action::kClose) {
      mode_ = Mode::kList;
      Reload();
    }
    return true;
  }

  // Overtype only changes the cursor's shape, which shows Normal mode. It is
  // set as soon as the mode changes, since keys can arrive between redraws.
  void SyncCursorShape() {
    insert_cursor_ = !settings_.vim_mode || vim_.Mode() == VimMode::kInsert;
  }

  struct Snapshot {
    std::string text;
    int cursor = 0;
  };

  void Restore(std::vector<Snapshot>& from, std::vector<Snapshot>& to) {
    if (from.empty()) return;
    to.push_back({std::move(buffer_.text), cursor_});
    buffer_.text = std::move(from.back().text);
    cursor_ = from.back().cursor;
    from.pop_back();
  }

  bool Selecting() const {
    return mode_ == Mode::kEditor && (vim_.Mode() == VimMode::kVisual ||
                                      vim_.Mode() == VimMode::kVisualLine);
  }

  std::string_view ModeName() const {
    switch (vim_.Mode()) {
      case VimMode::kInsert:
        return "INSERT";
      case VimMode::kVisual:
        return "VISUAL";
      case VimMode::kVisualLine:
        return "VISUAL LINE";
      default:
        return "NORMAL";
    }
  }

  int PageStep() const {
    return std::max(1, view_box_.y_max - view_box_.y_min - 1);
  }

  Element PreviewView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    // Reading the note again on every frame would make moving around lag.
    if (parsed_ != buffer_.text) {
      parsed_ = buffer_.text;
      blocks_ = markdown::Parse(Encode(buffer_));
    }
    // The frame centres the focused line, so aim half a view further down.
    const int middle = scroll_ + (view_box_.y_max - view_box_.y_min) / 2;
    end_box_ = {0, 0, 0, -1};
    return vbox({RenderMarkdown(blocks_), text("") | reflect(end_box_)}) |
           focusPosition(0, middle) | yframe | reflect(view_box_);
  }

  // The input cannot highlight a range, so selections are drawn here.
  // Draws a field, or what stands for it while it is being typed in and empty.
  Element Field(const ftxui::Component& field) {
    return ActiveChild() == empty_ ? empty_->Render() : field->Render();
  }

  Element SelectionView() const {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const std::string_view all = buffer_.text;
    const auto cursor = static_cast<std::size_t>(cursor_);
    const auto height = static_cast<std::size_t>(Terminal::Size().dimy);
    std::size_t first = cursor == 0 ? 0 : all.rfind('\n', cursor - 1) + 1;
    for (std::size_t i = 0; i < height && first > 0; ++i) {
      first = first == 1 ? 0 : all.rfind('\n', first - 2) + 1;
    }
    Elements lines;
    for (std::size_t start = first;
         start <= all.size() && lines.size() < 2 * height;) {
      const auto end = std::min(all.find('\n', start), all.size());
      const auto from = std::clamp(selection_begin_, start, end);
      const auto to = std::clamp(selection_end_, start, end);
      std::string selected(all.substr(from, to - from));
      // Shows that an empty line is part of the selection.
      if (selected.empty() && selection_begin_ <= end && end < selection_end_) {
        selected = " ";
      }
      auto line = hbox({text(std::string(all.substr(start, from - start))),
                        text(selected) | inverted,
                        text(std::string(all.substr(to, end - to)))});
      if (cursor >= start && cursor <= end) {
        // Drawn over the line, after as much room as the text before it takes.
        const std::string before(all.substr(start, cursor - start));
        line = dbox({line, hbox({emptyElement() |
                                     size(WIDTH, EQUAL, string_width(before)),
                                 emptyElement() | size(WIDTH, EQUAL, 1) |
                                     focusCursorBlockBlinking})});
      }
      lines.push_back(std::move(line));
      start = end + 1;
    }
    return vbox(std::move(lines)) | yframe;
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
      scroll_ = 0;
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
    if (id != open_) scroll_ = 0;
    open_ = id;
    original_ = contents;
    buffer_ = Decode(contents);
    saved_ = buffer_.text;
    cursor_ = 0;
    vim_.Reset();
    SyncCursorShape();
    undo_.clear();
    redo_.clear();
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
  TuiSync sync_;
  std::function<void(const std::string&)> copy_;
  // Terminals do not let the clipboard be read, so this is what was copied
  // here.
  std::string clipboard_;
  ftxui::Component editor_;
  ftxui::Component selection_;
  ftxui::Component empty_;
  ftxui::Component search_;
  ftxui::Component name_;
  std::vector<std::string> notes_;
  std::vector<LinkRow> links_;
  std::size_t link_ = 0;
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
  Settings settings_;
  Vim vim_;
  std::vector<Snapshot> undo_;
  std::vector<Snapshot> redo_;
  std::size_t selection_begin_ = 0;
  std::size_t selection_end_ = 0;
  bool insert_cursor_ = true;
  bool preview_ = false;
  int scroll_ = 0;
  std::vector<markdown::Block> blocks_;
  std::string parsed_;
  ftxui::Box view_box_;
  ftxui::Box end_box_;
};

}  // namespace

ftxui::Event NotesChangedEvent() {
  return ftxui::Event::Special("mandua:notes-changed");
}

ftxui::Component MakeTui(Workspace& workspace, std::function<void()> quit,
                         TuiSync sync,
                         std::function<void(const std::string&)> copy) {
  return ftxui::Make<Tui>(workspace, std::move(quit), std::move(sync),
                          std::move(copy));
}

}  // namespace mandua
