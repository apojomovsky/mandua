#include "tui/tui.h"

#include <algorithm>
#include <exception>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>

#include "mandua/edit_session.h"
#include "mandua/markdown.h"
#include "mandua/settings.h"
#include "mandua/text.h"
#include "mandua/wiki_links.h"
#include "tui/colours.h"
#include "tui/editor.h"
#include "tui/preview.h"

namespace mandua {
namespace {

using ftxui::Element;
using ftxui::Event;

// The terminal interprets control bytes, so they never reach the screen.
std::string Printable(std::string text) {
  for (char& c : text) {
    if ((static_cast<unsigned char>(c) < 0x20 && c != '\n') || c == 0x7f) {
      c = ' ';
    }
  }
  return text;
}

enum class Mode {
  kList,
  kSearch,
  kEditor,
  kFind,
  kFormat,
  kNew,
  kDelete,
  kLinks
};

// What `Ctrl+T` offers, by the key that picks it.
struct FormatKey {
  std::string_view name;
  char key;
  markdown::Format format;
};
constexpr FormatKey kFormats[] = {
    {"text", '0', markdown::Format::kText},
    {"title", '1', markdown::Format::kTitle},
    {"subtitle", '2', markdown::Format::kSubtitle},
    {"section", '3', markdown::Format::kSection},
    {"bold", 'b', markdown::Format::kBold},
    {"italic", 'i', markdown::Format::kItalic},
    {"list", 'l', markdown::Format::kBullets},
    {"numbers", 'n', markdown::Format::kNumbers},
    {"checklist", 'c', markdown::Format::kTasks},
    {"quote", 'q', markdown::Format::kQuote},
    {"code", 'k', markdown::Format::kCode},
    {"link", 'w', markdown::Format::kLink},
};

// Terminals send this byte for Ctrl+].
const Event kFollow = Event::Special("\x1d");
// Around what is pasted into the terminal.
const Event kPasteBegin = Event::Special("\x1b[200~");
const Event kPasteEnd = Event::Special("\x1b[201~");

// One row of the links of a note.
struct LinkRow {
  std::string label;
  std::string target;
  bool backlink = false;
};

class Tui : public ftxui::ComponentBase {
 public:
  Tui(Workspace& workspace, std::function<void()> quit, TuiHost host)
      : workspace_(workspace),
        quit_(std::move(quit)),
        host_(std::move(host)),
        settings_(LoadSettings(workspace.Root())),
        session_(workspace) {
    EditorHost callbacks;
    callbacks.names = [this] {
      return workspace_.LinkNames(session_.Id());
    };
    callbacks.copy = [this](const std::string& text) {
      if (host_.copy) host_.copy(text);
    };
    callbacks.changed = [this] {
      if (host_.schedule) host_.schedule(settings_.autosave_ms);
    };
    callbacks.act = [this](VimResult::Action action) {
      if (!Save()) return;
      if (action == VimResult::Action::kClose) Leave();
    };
    editor_ = ftxui::Make<Editor>(settings_, std::move(callbacks));
    ftxui::InputOption line;
    line.multiline = false;
    line.cursor_position = &line_cursor_;
    line.transform = [](ftxui::InputState state) {
      return state.element;
    };
    search_ = ftxui::Input(&query_, line);
    name_ = ftxui::Input(&name_text_, line);
    find_ = ftxui::Input(&needle_, line);
    // FTXUI shows no cursor in an empty field, so this takes its place.
    empty_ = ftxui::Renderer([] {
      auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
      return ftxui::vbox({ftxui::hbox({cursor, ftxui::filler()})});
    });
    // Direct children, as FTXUI shows the cursor only in a component that is
    // the active child of every one above it.
    for (const ftxui::Component& part :
         {ftxui::Component(editor_), search_, name_, find_, empty_}) {
      Add(part);
    }
    Guard([this] {
      Reload();
    });
  }

  ftxui::Component ActiveChild() override {
    if (mode_ == Mode::kEditor || mode_ == Mode::kFormat) return editor_;
    if (mode_ == Mode::kSearch) return query_.empty() ? empty_ : search_;
    if (mode_ == Mode::kNew) return name_text_.empty() ? empty_ : name_;
    if (mode_ == Mode::kFind) return needle_.empty() ? empty_ : find_;
    return nullptr;
  }

  bool Focusable() const override { return true; }

  Element OnRender() override {
    editor_->SetEditing(Editing());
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
    const std::string& open = session_.Id();
    if (!open.empty()) {
      if (mode_ == Mode::kLinks) {
        body = LinksView();
      } else if (preview_ && !Editing()) {
        body = PreviewView();
      } else {
        body = editor_->Render();
      }
    }
    auto main = vbox({text(" " + open + (Dirty() ? "  ●" : "")) | color(kMuted),
                      separator(), body | flex});

    Element prompt = text(" " + Printable(status_)) | color(kAccent);
    Element hints;
    std::string keys =
        "↑↓ select  ⏎ edit  n new  / search  d delete  p preview  l links  "
        ", vim  q quit";
    if (host_.status && !host_.status().empty()) keys += "  s sync";
    if (preview_ && mode_ == Mode::kList) {
      keys = "p source  PgUp/PgDn scroll  ↑↓ select  ⏎ edit  q quit";
    }
    if (mode_ == Mode::kEditor) {
      keys =
          "Esc back  Ctrl+F find  Ctrl+T format  Ctrl+Z undo  "
          "Ctrl+] follow link  Ctrl+Q quit";
      if (!editor_->VimPrompt().empty()) {
        prompt = hbox({text(" " + Printable(editor_->VimPrompt())),
                       text(" ") | inverted});
      } else if (!editor_->Message().empty()) {
        prompt = text(" " + Printable(editor_->Message())) | color(kAccent);
      }
    } else if (mode_ == Mode::kFind) {
      prompt = hbox({text(" Find: ") | color(kAccent), Field(find_) | flex,
                     text(status_)});
      keys = "⏎ next  ↑↓ previous, next  Esc back to the note";
    } else if (mode_ == Mode::kFormat) {
      // Two rows, so that all of it fits in 80 columns.
      Elements rows[2];
      for (const auto& choice : kFormats) {
        auto& row = rows[&choice - kFormats < std::ssize(kFormats) / 2 ? 0 : 1];
        row.push_back(text(" " + std::string(1, choice.key)) | bold |
                      color(kAccent));
        row.push_back(text(" " + std::string(choice.name) + " "));
      }
      rows[1].push_back(text(" x") | bold | color(kAccent));
      rows[1].push_back(text(" tick"));
      prompt = hbox(std::move(rows[0]));
      hints = hbox(std::move(rows[1]));
    } else if (mode_ == Mode::kLinks) {
      keys = "↑↓ select  ⏎ open  Esc back";
    } else if (mode_ == Mode::kSearch) {
      keys = "type to filter  ↑↓ select  ⏎ keep  Esc clear";
    } else if (mode_ == Mode::kNew) {
      prompt = hbox({text(" New note (folder/name): ") | color(kAccent),
                     Field(name_) | flex, text(status_)});
      keys = "⏎ create  Esc cancel";
    } else if (mode_ == Mode::kDelete) {
      prompt = text(" Move " + open + " to trash? (y/N)") | bold;
      keys = "y confirm  any other key cancels";
    }
    if (!hints) hints = text(" " + keys) | color(kMuted);
    return vbox({hbox({text(" Mandu'a ") | bold | color(kAccent),
                       text("your second brain") | color(kMuted), filler(),
                       text(host_.status ? Printable(host_.status()) + " "
                                         : std::string()) |
                           color(kMuted)}),
                 separator(), hbox({sidebar, separator(), main | flex}) | flex,
                 separator(), hbox({prompt | flex, StateView()}), hints}) |
           border;
  }

  bool OnEvent(Event event) override {
    if (event.is_mouse()) return false;
    // tmux and others have their own codes for these, which FTXUI passes on.
    const std::string& code = event.input();
    if (code == "\x1b[1~" || code == "\x1b[7~" || code == "\x1bOH") {
      event = Event::Home;
    } else if (code == "\x1b[4~" || code == "\x1b[8~" || code == "\x1bOF") {
      event = Event::End;
    }
    Guard([&] {
      Handle(std::move(event));
    });
    return true;
  }

 private:
  bool Editing() const {
    return mode_ == Mode::kEditor || mode_ == Mode::kFind ||
           mode_ == Mode::kFormat;
  }

  // Mode, saved state, words and position of the note being edited.
  Element StateView() {
    if (!Editing() || mode_ == Mode::kFormat) return ftxui::text("");
    const std::string& text = editor_->Text();
    // Counting again on every frame would be felt in long notes.
    if (counted_ != text) {
      counted_ = text;
      words_ = CountWords(text);
    }
    std::string state = "  ";
    if (!editor_->ModeName().empty()) {
      state += std::string(editor_->ModeName()) + "  ";
    }
    state += session_.ReadOnly() ? "Read-only" : Dirty() ? "Editing" : "Saved";
    state += "  " + std::to_string(words_) + (words_ == 1 ? " word" : " words");
    return ftxui::text(state + "  " + editor_->Place() + " ") |
           ftxui::color(kMuted);
  }

  void Handle(Event event) {
    if (event == kPasteBegin) {
      pasted_.emplace();
      return;
    }
    if (pasted_ && event != NotesChangedEvent() && event != AutosaveEvent() &&
        event != Event::Custom) {
      if (event != kPasteEnd) {
        const auto& input = event.input();
        *pasted_ += input == "\r" ? "\n" : input;
        return;
      }
      return Paste(*std::exchange(pasted_, std::nullopt));
    }
    if (event == AutosaveEvent()) return Autosave();
    if (event == Event::CtrlQ || (event == Event::CtrlC && !Editing())) {
      return Quit();
    }
    if (event == Event::Custom) return;
    if (event == NotesChangedEvent()) return ShowChanges();
    quit_armed_ = false;
    if (mode_ == Mode::kDelete) {
      mode_ = Mode::kList;
      const std::string id = session_.Id();
      if (event == Event::Character('y') && workspace_.Trash(id)) {
        status_ = "Moved to .trash: " + id;
        session_.Close();
        Reload();
      }
      return;
    }
    if (mode_ == Mode::kNew) return HandleName(std::move(event));
    if (event == Event::CtrlN) return StartNew();
    if (mode_ == Mode::kFind) return HandleFind(std::move(event));
    if (mode_ == Mode::kFormat) return HandleFormat(event);
    if (event == Event::CtrlF && !session_.Id().empty()) return StartFind();
    if (mode_ == Mode::kSearch) return HandleSearch(std::move(event));
    if (mode_ == Mode::kEditor) return HandleEditor(std::move(event));
    if (mode_ == Mode::kLinks) return HandleLinks(event);
    HandleList(event);
  }

  void ShowLinks() {
    workspace_.InvalidateIndex();
    links_.clear();
    link_ = 0;
    for (const auto& link : workspace_.Backlinks(session_.Id())) {
      links_.push_back({link.id + ": " + link.text, link.id, true});
    }
    for (const auto& link : workspace_.Links(session_.Id())) {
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
    const auto id = workspace_.OpenLink(session_.Id(), target);
    query_.clear();
    Show(id);
    Edit();
    if (status_.empty()) status_ = "Opened " + id;
  }

  void FollowAtCursor() {
    const auto cursor = editor_->Cursor();
    for (const auto& link : FindWikiLinks(editor_->Text())) {
      if (cursor >= link.begin && cursor < link.end) return Follow(link.target);
    }
    status_ = "No link at the cursor";
  }

  // Selects a note in the list and opens it from its start.
  void Show(const std::string& id) {
    if (id != session_.Id()) Open(id);
    Reload();
  }

  void Edit() {
    mode_ = Mode::kEditor;
    // Before any key arrives, as several can come between two frames.
    editor_->SetEditing(true);
    status_ = session_.ReadOnly() ? "Read-only: not a text note" : "";
  }

  void Leave() {
    mode_ = Mode::kList;
    editor_->SetEditing(false);
    Reload();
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
    } else if (event == Event::Return && !session_.Id().empty()) {
      Edit();
    } else if (event == Event::Character('n')) {
      StartNew();
    } else if (event == Event::Character('/')) {
      StartSearch();
    } else if (event == Event::Character('d') && !session_.Id().empty()) {
      mode_ = Mode::kDelete;
    } else if (event == Event::Character('p') && !session_.Id().empty()) {
      preview_ = !preview_;
      scroll_ = 0;
    } else if (event == Event::PageDown && preview_) {
      // The end marker is drawn only once the last line is on screen.
      if (end_box_.y_min > end_box_.y_max) scroll_ += PageStep();
    } else if (event == Event::PageUp && preview_) {
      scroll_ = std::max(0, scroll_ - PageStep());
    } else if (event == Event::PageDown || event == Event::PageUp) {
      editor_->Scroll(event == Event::PageDown ? 1 : -1);
    } else if (event == Event::Character('l') && !session_.Id().empty()) {
      ShowLinks();
    } else if (event == Event::Character('s') && host_.request) {
      host_.request();
    } else if (event == Event::Character(',')) {
      settings_.vim_mode = !settings_.vim_mode;
      SaveSettings(workspace_.Root(), settings_);
      editor_->Configure(settings_);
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
    const std::string id = session_.Id();
    const bool changed = session_.Refresh();
    Relist();
    if (session_.Id().empty()) {
      status_ = "Removed elsewhere: " + id;
      Leave();
    } else if (changed) {
      editor_->Load(session_.Contents(), session_.ReadOnly(),
                    editor_->Cursor());
      editor_->SetEditing(Editing());
    }
  }

  void HandleEditor(const Event& event) {
    status_.clear();
    if (event == kFollow) {
      FollowAtCursor();
    } else if (event == Event::CtrlS) {
      if (Save() && status_.empty()) status_ = "Saved " + session_.Id();
    } else if (event == Event::CtrlT) {
      if (!session_.ReadOnly()) mode_ = Mode::kFormat;
    } else if (!editor_->OnEvent(event) && event == Event::Escape) {
      if (Save()) Leave();
    }
  }

  void HandleFormat(const Event& event) {
    mode_ = Mode::kEditor;
    if (event == Event::Character('x')) return editor_->ToggleTask();
    for (const auto& choice : kFormats) {
      if (event == Event::Character(choice.key)) {
        return editor_->Apply(choice.format);
      }
    }
  }

  void StartFind() {
    if (!Editing()) Edit();
    mode_ = Mode::kFind;
    status_.clear();
    line_cursor_ = static_cast<int>(needle_.size());
  }

  void HandleFind(Event event) {
    bool forward = true;
    bool stay = false;
    if (event == Event::Escape || event == Event::CtrlF) {
      mode_ = Mode::kEditor;
      status_.clear();
      return;
    }
    if (event == Event::ArrowUp) {
      forward = false;
    } else if (event != Event::ArrowDown && event != Event::Return) {
      const std::string before = needle_;
      find_->OnEvent(std::move(event));
      if (needle_ == before) return;
      stay = true;
    }
    const bool found = editor_->Find(needle_, forward, stay);
    status_ = found ? "" : "Not found ";
  }

  void Paste(std::string text) {
    if (mode_ == Mode::kEditor) return editor_->Paste(text);
    const auto field = mode_ == Mode::kSearch ? search_
                       : mode_ == Mode::kNew  ? name_
                       : mode_ == Mode::kFind ? find_
                                              : nullptr;
    // In the list the text would be taken for commands.
    if (field == nullptr) return;
    text.resize(std::min(text.find('\n'), text.size()));
    field->OnEvent(Event::Character(std::move(text)));
    if (mode_ == Mode::kSearch) Reload();
  }

  void Autosave() {
    if (Dirty()) Save();
  }

  int PageStep() const {
    return std::max(1, view_box_.y_max - view_box_.y_min - 1);
  }

  Element PreviewView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    // Reading the note again on every frame would make moving around lag.
    if (parsed_ != editor_->Text()) {
      parsed_ = editor_->Text();
      blocks_ = markdown::Parse(parsed_);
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
      Show(id);
      Edit();
      editor_->SetCursor(editor_->Text().size());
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

  bool Dirty() const {
    return !session_.Id().empty() && !session_.ReadOnly() &&
           editor_->Text() != session_.Contents();
  }

  bool Save() {
    if (!Dirty()) return true;
    try {
      const auto result = session_.Save(editor_->Text());
      if (result && result->conflict) {
        Relist();
        status_ = "Changed on disk! Your version is in " + result->id;
      }
      return true;
    } catch (const std::exception& error) {
      status_ = std::string("Save failed: ") + error.what();
      return false;
    }
  }

  void Open(const std::string& id) {
    scroll_ = 0;
    session_.Open(id);
    editor_->Load(session_.Contents(), session_.ReadOnly());
  }

  void Relist() {
    notes_ = workspace_.Notes(query_);
    const auto found = std::find(notes_.begin(), notes_.end(), session_.Id());
    selected_ = found == notes_.end()
                    ? 0
                    : static_cast<std::size_t>(found - notes_.begin());
  }

  // Only called while the note is saved, so reopening cannot lose edits.
  void Reload() {
    Relist();
    if (notes_.empty()) {
      session_.Close();
      editor_->Load("", false);
    } else if (notes_[selected_] != session_.Id()) {
      Open(notes_[selected_]);
    } else if (session_.Refresh()) {
      editor_->Load(session_.Contents(), session_.ReadOnly(),
                    editor_->Cursor());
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
  TuiHost host_;
  Settings settings_;
  EditSession session_;
  std::shared_ptr<Editor> editor_;
  ftxui::Component search_;
  ftxui::Component name_;
  ftxui::Component find_;
  ftxui::Component empty_;
  std::vector<std::string> notes_;
  std::vector<LinkRow> links_;
  std::size_t link_ = 0;
  std::size_t selected_ = 0;
  Mode mode_ = Mode::kList;
  std::string needle_;
  std::string query_;
  std::string name_text_;
  std::string status_;
  int line_cursor_ = 0;
  bool quit_armed_ = false;
  // Text being pasted, while it arrives.
  std::optional<std::string> pasted_;
  std::string counted_;
  std::size_t words_ = 0;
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

ftxui::Event AutosaveEvent() {
  return ftxui::Event::Special("mandua:autosave");
}

ftxui::Component MakeTui(Workspace& workspace, std::function<void()> quit,
                         TuiHost host) {
  return ftxui::Make<Tui>(workspace, std::move(quit), std::move(host));
}

}  // namespace mandua
