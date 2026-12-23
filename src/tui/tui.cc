#include "tui/tui.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/box.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/about.h"
#include "mandua/commands.h"
#include "mandua/edit_session.h"
#include "mandua/files.h"
#include "mandua/markdown.h"
#include "mandua/note_tree.h"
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
  kName,
  kDelete,
  kLinks,
  kPalette,
  kAbout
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

// A note or folder of the sidebar.
struct Item {
  std::string path;
  bool folder = false;
};

// What a name is asked for.
enum class Naming { kNote, kFolder, kRename };

std::string FolderOf(const std::string& path) {
  const auto slash = path.find_last_of('/');
  return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::string Notes(std::size_t count) {
  return std::to_string(count) + (count == 1 ? " note" : " notes");
}

std::string Relinked(std::size_t notes) {
  return notes == 0 ? "" : ", updated links in " + Notes(notes);
}

// Rows that the wheel moves by.
constexpr int kWheelRows = 3;
constexpr auto kDoubleClick = std::chrono::milliseconds(400);

// A row of the palette.
struct Offer {
  enum class Kind { kNote, kCreate, kCommand };
  Kind kind = Kind::kNote;
  // Note, new name or command title.
  std::string key;
  std::string label;
  std::string detail;
};

constexpr int kPaletteWidth = 56;
constexpr int kPaletteRows = 12;

// Builds its contents only once it knows its place on the screen.
class Placed : public ftxui::Node {
 public:
  explicit Placed(std::function<Element(const ftxui::Box&)> build)
      : build_(std::move(build)) {}

  void ComputeRequirement() override {
    requirement_ = {};
    requirement_.flex_grow_x = requirement_.flex_grow_y = 1;
    requirement_.flex_shrink_x = requirement_.flex_shrink_y = 1;
  }

  void Render(ftxui::Screen& screen) override {
    const auto content = build_(box_);
    content->ComputeRequirement();
    content->SetBox(box_);
    content->Render(screen);
  }

 private:
  std::function<Element(const ftxui::Box&)> build_;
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
    palette_ = ftxui::Input(&wanted_, line);
    // FTXUI shows no cursor in an empty field, so this takes its place.
    empty_ = ftxui::Renderer([] {
      auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
      return ftxui::vbox({ftxui::hbox({cursor, ftxui::filler()})});
    });
    // Direct children, as FTXUI shows the cursor only in a component that is
    // the active child of every one above it.
    for (const ftxui::Component& part :
         {ftxui::Component(editor_), search_, name_, find_, palette_, empty_}) {
      Add(part);
    }
    Guard([this] {
      Reload();
    });
    if (host_.mouse) host_.mouse(settings_.mouse);
  }

  ftxui::Component ActiveChild() override {
    if (mode_ == Mode::kEditor || mode_ == Mode::kFormat) return editor_;
    if (mode_ == Mode::kSearch) return query_.empty() ? empty_ : search_;
    if (mode_ == Mode::kName) return name_text_.empty() ? empty_ : name_;
    if (mode_ == Mode::kFind) return needle_.empty() ? empty_ : find_;
    if (mode_ == Mode::kPalette) return wanted_.empty() ? empty_ : palette_;
    return nullptr;
  }

  bool Focusable() const override { return true; }

  Element OnRender() override {
    editor_->SetEditing(Editing());
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Element top = text(" Notes") | bold;
    if (mode_ == Mode::kSearch || !query_.empty()) {
      auto search = mode_ == Mode::kSearch ? Field(search_) : search_->Render();
      top = hbox({text(" / ") | color(kAccent), search | flex});
    }
    auto sidebar = vbox({top, separator(),
                         std::make_shared<Placed>([this](const Box& box) {
                           return ListView(box);
                         })}) |
                   size(WIDTH, EQUAL, 30);
    Element body = text(entries_.empty() ? "Press n to write your first note"
                                         : "Select a note to read it") |
                   color(kMuted) | center;
    const std::string& open = session_.Id();
    if (mode_ == Mode::kAbout) {
      body = AboutView();
    } else if (!open.empty()) {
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
    std::string keys = preview_ ? "p source  PgUp/PgDn scroll" : "p preview";
    keys += "  l links  Ctrl+P open  > commands  q quit";
    if (host_.status && !host_.status().empty()) keys += "  s sync";
    // Two rows, unless there is something to say.
    if (mode_ == Mode::kList && status_.empty()) {
      prompt = text(chosen_.folder ? " ⏎ ←→ fold  n new note here  f new folder"
                                     "  r rename or move  d trash  / search"
                                   : " ⏎ edit  n new  f folder  r rename or "
                                     "move  c copy  d trash  / search") |
               color(kMuted);
    }
    if (mode_ == Mode::kEditor) {
      keys =
          "Esc back  Ctrl+P open  Ctrl+F find  Ctrl+T format  Ctrl+] link  "
          "Ctrl+Q quit";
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
        row.push_back(hbox({text(" " + std::string(1, choice.key)) | bold |
                                color(kAccent),
                            text(" " + std::string(choice.name) + " ")}) |
                      reflect(format_boxes_[&choice - kFormats]));
      }
      rows[1].push_back(
          hbox({text(" x") | bold | color(kAccent), text(" tick")}) |
          reflect(format_boxes_[std::size(kFormats)]));
      prompt = hbox(std::move(rows[0]));
      hints = hbox(std::move(rows[1]));
    } else if (mode_ == Mode::kLinks) {
      keys = "↑↓ select  ⏎ open  Esc back";
    } else if (mode_ == Mode::kPalette) {
      keys = "type to find a note  > commands  ↑↓ select  ⏎ accept  Esc close";
    } else if (mode_ == Mode::kAbout) {
      keys = "any key goes back";
    } else if (mode_ == Mode::kSearch) {
      keys = "type to filter  ↑↓ select  ⏎ keep  Esc clear";
    } else if (mode_ == Mode::kName) {
      const bool rename = naming_ == Naming::kRename;
      const char* label = rename                       ? " New name: "
                          : naming_ == Naming::kFolder ? " New folder: "
                                                       : " New note: ";
      prompt = hbox({text(label) | color(kAccent), Field(name_) | flex,
                     text(Printable(status_))});
      keys = rename ? "⏎ rename  / moves to a folder  Esc cancel"
                    : "⏎ create  / puts it in a folder  Esc cancel";
    } else if (mode_ == Mode::kDelete) {
      prompt = text(" Move " + Printable(target_.path) +
                    (target_.folder ? " with " + Notes(target_notes_) : "") +
                    " to trash? (y/N)") |
               bold;
      keys = "y confirm  any other key cancels";
    }
    if (!hints) hints = text(" " + keys) | color(kMuted);
    auto screen =
        vbox({hbox({text(" Mandu'a ") | bold | color(kAccent),
                    text("your second brain") | color(kMuted), filler(),
                    text(host_.status ? Printable(host_.status()) + " "
                                      : std::string()) |
                        color(kMuted)}),
              separator(), hbox({sidebar, separator(), main | flex}) | flex,
              separator(), hbox({prompt | flex, StateView()}), hints}) |
        border;
    if (mode_ != Mode::kPalette) return screen;
    return dbox({std::move(screen), PaletteView()});
  }

  bool OnEvent(Event event) override {
    if (event.is_mouse()) {
      Guard([&] {
        HandleMouse(event.mouse());
      });
      return true;
    }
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
           mode_ == Mode::kFormat ||
           (mode_ == Mode::kPalette && back_ == Mode::kEditor);
  }

  bool NoteOpen() {
    if (session_.Id().empty()) status_ = "No note is open";
    return !session_.Id().empty();
  }

  // Goes to the open note for a command that works on its text.
  bool EditNote() {
    if (!NoteOpen()) return false;
    if (!Editing()) Edit();
    return true;
  }

  // Only rows on screen are drawn, so that typing stays fast however many notes
  // there are.
  Element ListView(const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    list_box_ = box;
    if (rows_.empty()) {
      return text(query_.empty() ? " No notes yet. Press n."
                                 : " No matching notes") |
             color(kMuted);
    }
    const auto height =
        static_cast<std::size_t>(std::max(box.y_max - box.y_min + 1, 1));
    if (list_follow_) {
      const std::size_t at = selected_;
      if (at < list_top_) {
        list_top_ = at;
        // The first note brings the folders above it.
        while (list_top_ > 0 && rows_[list_top_ - 1].folder) --list_top_;
      }
      if (at >= list_top_ + height) list_top_ = at - height + 1;
    }
    list_top_ =
        std::min(list_top_, rows_.size() - std::min(height, rows_.size()));
    Elements shown;
    const std::size_t last = std::min(rows_.size(), list_top_ + height);
    for (std::size_t i = list_top_; i < last; ++i) {
      const TreeRow& entry = rows_[i];
      std::string label(static_cast<std::size_t>(1 + 2 * entry.depth), ' ');
      if (entry.folder) {
        const bool folded = query_.empty() && collapsed_.contains(entry.path);
        label += folded ? "▸ " : "▾ ";
      }
      auto row = text(label + entry.name);
      if (i == selected_) {
        row = row | bold | color(kAccent) | inverted;
      } else if (entry.folder) {
        row = row | color(kMuted);
      } else if (entry.path == session_.Id()) {
        row = row | color(kAccent);
      }
      if (drop_ && i != selected_ &&
          (drop_->empty() || entry.path == *drop_ ||
           entry.path.starts_with(*drop_ + "/"))) {
        row = row | bgcolor(kRaised);
      }
      shown.push_back(std::move(row));
    }
    return vbox(std::move(shown));
  }

  bool Chosen(const TreeRow& row) const {
    return row.path == chosen_.path && row.folder == chosen_.folder;
  }

  // Works out the rows, keeping the selection where it was if it still exists.
  void Arrange() {
    rows_ = BuildTree(entries_,
                      query_.empty() ? collapsed_ : std::set<std::string>{});
    if (Editing()) chosen_ = {session_.Id(), false};
    auto found = Find();
    if (found == rows_.end() && query_.empty()) {
      // Hidden notes are stood for by the folder that hides them.
      const std::string path = chosen_.path;
      for (auto slash = path.find('/'); slash != std::string::npos;
           slash = path.find('/', slash + 1)) {
        if (!collapsed_.contains(path.substr(0, slash))) continue;
        chosen_ = {path.substr(0, slash), true};
        found = Find();
        break;
      }
    }
    if (found == rows_.end() && !rows_.empty()) {
      const auto is_note = [](const TreeRow& row) {
        return !row.folder;
      };
      const auto near =
          rows_.begin() + static_cast<std::ptrdiff_t>(std::min(
                              query_.empty() ? selected_ : 0, rows_.size()));
      found = std::find_if(near, rows_.end(), is_note);
      if (found == rows_.end()) {
        const auto before = std::find_if(std::make_reverse_iterator(near),
                                         rows_.rend(), is_note);
        found = before == rows_.rend() ? rows_.begin() : before.base() - 1;
      }
      chosen_ = {found->path, found->folder};
    }
    selected_ = static_cast<std::size_t>(found - rows_.begin());
  }

  std::vector<TreeRow>::iterator Find() {
    return std::find_if(rows_.begin(), rows_.end(), [this](const auto& row) {
      return Chosen(row);
    });
  }

  void Fold(const std::string& folder) {
    if (!query_.empty()) return;
    if (!collapsed_.erase(folder)) collapsed_.insert(folder);
    if (!Editing()) chosen_ = {folder, true};
    list_follow_ = true;
    Arrange();
  }

  // Left folds, or goes to the folder around; right unfolds, or goes inside.
  void Turn(bool inwards) {
    if (rows_.empty() || !query_.empty()) return;
    const TreeRow row = rows_[selected_];
    const bool open = row.folder && !collapsed_.contains(row.path);
    if (row.folder && open != inwards) return Fold(row.path);
    if (inwards) {
      if (open) Move(1);
      return;
    }
    const auto folder = FolderOf(row.path);
    if (folder.empty()) return;
    chosen_ = {folder, true};
    list_follow_ = true;
    Arrange();
  }

  void HandleMouse(const ftxui::Mouse& mouse) {
    using ftxui::Mouse;
    if (mode_ == Mode::kPalette) return PointPalette(mouse);
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return Wheel(mouse.x, mouse.y,
                   mouse.button == Mouse::WheelDown ? kWheelRows : -kWheelRows);
    }
    if (mouse.motion == Mouse::Released) {
      dragging_ = false;
      editor_->Release();
      return Drop();
    }
    if (mouse.button != Mouse::Left) return;
    if (mouse.motion == Mouse::Moved) {
      if (dragging_ && mode_ == Mode::kEditor) editor_->Drag(mouse.x, mouse.y);
      if (grabbed_) DragItem(mouse.x, mouse.y);
      return;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool twice = now - clicked_ < kDoubleClick && clicked_x_ == mouse.x &&
                       clicked_y_ == mouse.y;
    // A third click starts again.
    clicked_ = twice ? std::chrono::steady_clock::time_point() : now;
    clicked_x_ = mouse.x;
    clicked_y_ = mouse.y;
    quit_armed_ = false;
    grabbed_.reset();
    if (mode_ == Mode::kAbout) mode_ = Mode::kList;
    if (mode_ == Mode::kFormat) {
      for (std::size_t i = 0; i < std::size(format_boxes_); ++i) {
        if (format_boxes_[i].Contain(mouse.x, mouse.y)) {
          return PickFormat(i < std::size(kFormats) ? kFormats[i].key : 'x');
        }
      }
    }
    if (list_box_.Contain(mouse.x, mouse.y)) return ClickList(mouse.y, twice);
    if (session_.Id().empty()) return;
    if (mode_ == Mode::kLinks) return ClickLinks(mouse.x, mouse.y);
    if (preview_ && !Editing()) return ClickPreview(mouse.x, mouse.y);
    ClickNote(mouse, twice);
  }

  void Wheel(int x, int y, int rows) {
    if (list_box_.Contain(x, y)) {
      list_follow_ = false;
      const auto step = static_cast<std::size_t>(std::abs(rows));
      // Drawing limits it to the last page.
      list_top_ =
          rows > 0 ? list_top_ + step : list_top_ - std::min(step, list_top_);
    } else if (mode_ == Mode::kLinks) {
      HandleLinks(rows > 0 ? Event::ArrowDown : Event::ArrowUp);
    } else if (preview_ && !Editing()) {
      ScrollPreview(rows);
    } else if (editor_->Contains(x, y)) {
      editor_->ScrollRows(rows);
    }
  }

  void ClickList(int y, bool twice) {
    const auto row = list_top_ + static_cast<std::size_t>(y - list_box_.y_min);
    if (row >= rows_.size()) return;
    const Item item{rows_[row].path, rows_[row].folder};
    if (!Save()) return;
    if (query_.empty()) {
      grabbed_ = item;
      grabbed_y_ = y;
      moved_ = false;
    }
    if (item.folder) {
      // It folds once the button is up, unless it was dragged.
      if (query_.empty() && !Editing()) {
        mode_ = Mode::kList;
        status_.clear();
        chosen_ = item;
        selected_ = row;
      }
      return;
    }
    // Keys keep their meaning, so that typing is not taken for commands.
    const bool edit = Editing() || twice;
    mode_ = Mode::kList;
    status_.clear();
    chosen_ = item;
    selected_ = row;
    if (item.path != session_.Id()) Open(item.path);
    if (edit) Edit();
  }

  // The folder that would receive what is dragged, if that changes anything.
  std::optional<std::string> DropFolder(int x, int y) const {
    if (!list_box_.Contain(x, y)) return std::nullopt;
    const auto row = list_top_ + static_cast<std::size_t>(y - list_box_.y_min);
    std::string folder;
    if (row < rows_.size()) {
      folder = rows_[row].folder ? rows_[row].path : FolderOf(rows_[row].path);
    }
    const bool inside =
        grabbed_->folder && (folder + "/").starts_with(grabbed_->path + "/");
    if (inside || folder == FolderOf(grabbed_->path)) return std::nullopt;
    return folder;
  }

  void DragItem(int x, int y) {
    if (y != grabbed_y_) moved_ = true;
    if (!moved_) return;
    drop_ = DropFolder(x, y);
    status_ = "";
    if (drop_) {
      status_ = "Move " + grabbed_->path + " to " +
                (drop_->empty() ? "the top" : *drop_ + "/");
    }
  }

  void Drop() {
    const auto item = std::exchange(grabbed_, std::nullopt);
    const auto folder = std::exchange(drop_, std::nullopt);
    if (!item) return;
    if (!moved_) {
      if (item->folder) Fold(item->path);
      return;
    }
    if (!folder) return;
    status_.clear();
    const auto name = item->path.substr(item->path.find_last_of('/') + 1);
    Relocate(*item, folder->empty() ? name : *folder + "/" + name);
  }

  // Renames or moves a note or folder, which stays selected.
  void Relocate(const Item& item, const std::string& name) {
    // Links are rewritten on disk, so every edit has to be there first.
    if (!Save()) return;
    std::string path;
    std::size_t relinked = 0;
    if (item.folder) {
      const FolderMove move = workspace_.RenameFolder(item.path, name);
      path = move.path;
      relinked = move.relinked.size();
      MoveCollapsed(collapsed_, item.path, path);
      for (const auto& [before, after] : move.notes) {
        if (before == session_.Id()) {
          if (session_.Follow(after)) LoadAgain();
          break;
        }
      }
    } else {
      std::vector<std::string> changed;
      if (item.path == session_.Id()) {
        const std::string before = session_.Contents();
        path = session_.Rename(name, &changed);
        if (session_.Contents() != before) LoadAgain();
      } else {
        path = workspace_.Rename(item.path, name, &changed);
      }
      relinked = changed.size();
    }
    RevealPath(collapsed_, path);
    if (!Editing()) chosen_ = {path, item.folder};
    list_follow_ = true;
    if (Editing()) {
      if (session_.Refresh()) LoadAgain();
      Relist();
    } else {
      Reload();
    }
    if (path != item.path) status_ = "Moved to " + path + Relinked(relinked);
  }

  // Shows the note as it now is on disk, without losing the place.
  void LoadAgain() {
    editor_->Load(session_.Contents(), session_.ReadOnly(), editor_->Cursor());
  }

  void ClickLinks(int x, int y) {
    for (std::size_t i = 0; i < link_boxes_.size(); ++i) {
      if (link_boxes_[i].Contain(x, y)) return Follow(links_[i].target);
    }
  }

  void ClickPreview(int x, int y) {
    if (!view_box_.Contain(x, y)) return;
    LeavePrompt();
    for (std::size_t i = 0; i < targets_.tasks.size(); ++i) {
      if (!targets_.tasks[i].Contain(x, y)) continue;
      if (editor_->TickTask(i, targets_.tasks.size())) return SaveTick();
      status_ = "This task can only be ticked in the editor";
      return;
    }
    for (const auto& link : targets_.links) {
      // By value, as opening the note draws other links.
      if (link.box.Contain(x, y)) return Follow(std::string(link.target));
    }
  }

  void ClickNote(const ftxui::Mouse& mouse, bool twice) {
    const int x = mouse.x;
    const int y = mouse.y;
    if (mode_ == Mode::kEditor && editor_->PickName(x, y)) return;
    if (!editor_->Contains(x, y)) return;
    LeavePrompt();
    if (mouse.control) {
      const auto at = editor_->PositionAt(x, y);
      if (FollowAt(at)) return;
    }
    if (editor_->TickAt(x, y)) {
      if (!Editing()) SaveTick();
      return;
    }
    dragging_ = true;
    editor_->Press(x, y, twice);
    Edit();
  }

  // A click elsewhere answers no to a question and closes a field.
  void LeavePrompt() {
    status_.clear();
    mode_ = Editing() ? Mode::kEditor : Mode::kList;
  }

  // Outside the editor notes are taken to be saved.
  void SaveTick() {
    if (!Save()) Edit();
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
    if (drop_) status_.clear();
    grabbed_.reset();
    drop_.reset();
    if (mode_ == Mode::kAbout) {
      mode_ = Mode::kList;
      return;
    }
    if (mode_ == Mode::kDelete) {
      mode_ = back_;
      if (event == Event::Character('y')) Trash();
      return;
    }
    if (mode_ == Mode::kName) return HandleName(std::move(event));
    if (mode_ == Mode::kPalette) return HandlePalette(std::move(event));
    if (event == Event::CtrlP) return QuickOpen();
    if (event == Event::CtrlN) return NewNote();
    if (event == Event::F2 && Editing()) return Rename();
    if (mode_ == Mode::kFind) return HandleFind(std::move(event));
    if (mode_ == Mode::kFormat) return HandleFormat(event);
    if (event == Event::CtrlF) return StartFind();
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

  // Opens the linked note, creating it if there is none. Editing goes on, and
  // so does reading.
  void Follow(const std::string& target) {
    if (!Save()) return;
    const bool edit = mode_ != Mode::kList;
    const auto id = workspace_.OpenLink(session_.Id(), target);
    query_.clear();
    Show(id);
    if (edit) Edit();
    if (status_.empty()) status_ = "Opened " + id;
  }

  bool FollowAt(std::size_t position) {
    for (const auto& link : FindWikiLinks(editor_->Text())) {
      if (position >= link.begin && position < link.end) {
        Follow(link.target);
        return true;
      }
    }
    return false;
  }

  // Selects a note in the list and opens it from its start.
  void Show(const std::string& id) {
    if (id != session_.Id()) Open(id);
    RevealPath(collapsed_, id);
    chosen_ = {id, false};
    Reload();
  }

  void Edit() {
    mode_ = Mode::kEditor;
    // Before any key arrives, as several can come between two frames.
    editor_->SetEditing(true);
    status_ = session_.ReadOnly() ? "Read-only: not a text note" : "";
    // A folder may have been selected while this note was shown.
    if (chosen_.folder || chosen_.path != session_.Id()) {
      RevealPath(collapsed_, session_.Id());
      Arrange();
    }
  }

  void Leave() {
    mode_ = Mode::kList;
    editor_->SetEditing(false);
    Reload();
  }

  Element LinksView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Elements rows;
    link_boxes_.assign(links_.size(), {0, -1, 0, -1});
    for (const bool backlinks : {true, false}) {
      rows.push_back(text(backlinks ? " Linked from" : " Links to") | bold);
      const auto before = rows.size();
      for (std::size_t i = 0; i < links_.size(); ++i) {
        if (links_[i].backlink != backlinks) continue;
        auto row = text("   " + Printable(links_[i].label));
        if (i == link_) row = row | color(kAccent) | inverted | focus;
        rows.push_back(row | reflect(link_boxes_[i]));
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
    list_follow_ = true;
    if (event == Event::ArrowUp || event == Event::Character('k')) {
      Move(-1);
    } else if (event == Event::ArrowDown || event == Event::Character('j')) {
      Move(1);
    } else if (event == Event::ArrowLeft || event == Event::ArrowRight) {
      Turn(event == Event::ArrowRight);
    } else if (event == Event::Return) {
      if (chosen_.folder && !rows_.empty()) {
        Fold(chosen_.path);
      } else if (!session_.Id().empty()) {
        Edit();
      }
    } else if (event == Event::F2) {
      Rename();
    } else if (event == Event::Delete) {
      AskTrash();
    } else if (event == Event::PageDown && preview_) {
      ScrollPreview(PageStep());
    } else if (event == Event::PageUp && preview_) {
      ScrollPreview(-PageStep());
    } else if (event == Event::PageDown || event == Event::PageUp) {
      editor_->Scroll(event == Event::PageDown ? 1 : -1);
    } else if (event == Event::Escape && !query_.empty()) {
      query_.clear();
      Reload();
    } else if (event.is_character()) {
      for (const auto& action : Actions()) {
        if (action.key != 0 && event.input() == std::string(1, action.key)) {
          return (this->*action.run)();
        }
      }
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
    if (!id.empty() && session_.Id().empty()) {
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
      FollowLink();
    } else if (event == Event::CtrlS) {
      SaveNote();
    } else if (event == Event::CtrlT) {
      if (!session_.ReadOnly()) mode_ = Mode::kFormat;
    } else if (!editor_->OnEvent(event) && event == Event::Escape) {
      if (Save()) Leave();
    }
  }

  void HandleFormat(const Event& event) {
    const std::string& key = event.input();
    PickFormat(event.is_character() && key.size() == 1 ? key[0] : '\0');
  }

  void PickFormat(char key) {
    mode_ = Mode::kEditor;
    if (key == 'x') return editor_->ToggleTask();
    for (const auto& choice : kFormats) {
      if (key == choice.key) return editor_->Apply(choice.format);
    }
  }

  void StartFind() {
    if (!EditNote()) return;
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
    const auto field = mode_ == Mode::kSearch    ? search_
                       : mode_ == Mode::kName    ? name_
                       : mode_ == Mode::kFind    ? find_
                       : mode_ == Mode::kPalette ? palette_
                                                 : nullptr;
    // In the list the text would be taken for commands.
    if (field == nullptr) return;
    text.resize(std::min(text.find('\n'), text.size()));
    field->OnEvent(Event::Character(std::move(text)));
    if (mode_ == Mode::kSearch) Reload();
    if (mode_ == Mode::kPalette) FillPalette();
  }

  void Autosave() {
    if (Dirty()) Save();
  }

  void ScrollPreview(int rows) {
    // The end marker is drawn only once the last line is on screen.
    if (rows > 0 && end_box_.y_min <= end_box_.y_max) return;
    scroll_ = std::max(0, scroll_ + rows);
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
    return vbox({RenderMarkdown(blocks_, targets_),
                 text("") | reflect(end_box_)}) |
           focusPosition(0, middle) | yframe | reflect(view_box_);
  }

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
      mode_ = back_;
      status_.clear();
    } else if (event == Event::Return && naming_ == Naming::kFolder) {
      const auto path = workspace_.CreateFolder(name_text_);
      mode_ = Mode::kList;
      query_.clear();
      RevealPath(collapsed_, path);
      chosen_ = {path, true};
      list_follow_ = true;
      Reload();
      status_ = "Created folder " + path;
    } else if (event == Event::Return && naming_ == Naming::kRename) {
      status_.clear();
      try {
        mode_ = back_;
        Relocate(target_, name_text_);
      } catch (...) {
        mode_ = Mode::kName;
        throw;
      }
    } else if (event == Event::Return) {
      CreateNote(name_text_);
    } else {
      name_->OnEvent(std::move(event));
    }
  }

  void AskName(Naming naming) {
    if (!Save()) return;
    back_ = Editing() ? Mode::kEditor : Mode::kList;
    name_text_.clear();
    if (naming == Naming::kRename) {
      name_text_ = target_.path;
    } else if (back_ == Mode::kList && chosen_.folder && !rows_.empty()) {
      name_text_ = chosen_.path + "/";
    }
    naming_ = naming;
    mode_ = Mode::kName;
    status_.clear();
    line_cursor_ = static_cast<int>(name_text_.size());
  }

  void CreateNote(const std::string& name) {
    const auto id = workspace_.Create(name);
    query_.clear();
    Show(id);
    Edit();
    editor_->SetCursor(editor_->Text().size());
    status_ = "Created " + id;
  }

  // What a command about notes means: the one being edited, or the selection.
  bool Target() {
    target_ = Editing() ? Item{session_.Id(), false} : chosen_;
    if (Editing() || !rows_.empty()) return true;
    status_ = "Nothing is selected";
    return false;
  }

  void AskTrash() {
    if (!Target()) return;
    back_ = Editing() ? Mode::kEditor : Mode::kList;
    if (target_.folder) {
      std::error_code error;
      const auto folder = workspace_.Root() / PathFromUtf8(target_.path);
      if (std::filesystem::is_empty(folder, error) && !error) {
        // Nothing is lost, so nothing is asked.
        workspace_.RemoveFolder(target_.path);
        collapsed_.erase(target_.path);
        Reload();
        status_ = "Removed folder " + target_.path;
        return;
      }
      const auto notes = workspace_.Notes();
      target_notes_ = static_cast<std::size_t>(
          std::count_if(notes.begin(), notes.end(), [this](const auto& id) {
            return id.starts_with(target_.path + "/");
          }));
    }
    mode_ = Mode::kDelete;
  }

  void Trash() {
    if (!Save()) return;
    mode_ = Mode::kList;
    editor_->SetEditing(false);
    const std::string path = target_.path;
    if (target_.folder) {
      workspace_.TrashFolder(path);
      if (session_.Id().starts_with(path + "/")) session_.Close();
    } else {
      if (!workspace_.Trash(path)) return;
      if (session_.Id() == path) session_.Close();
    }
    Reload();
    status_ = "Moved to .trash: " + path;
  }

  void StartSearch() {
    if (!Save()) return;
    mode_ = Mode::kSearch;
    workspace_.InvalidateIndex();
    line_cursor_ = static_cast<int>(query_.size());
    Reload();
  }

  void NewNote() { AskName(Naming::kNote); }
  void NewFolder() { AskName(Naming::kFolder); }

  void Rename() {
    if (Target()) AskName(Naming::kRename);
  }

  void SaveNote() {
    if (NoteOpen() && Save() && status_.empty()) {
      status_ = "Saved " + session_.Id();
    }
  }

  void Duplicate() {
    if (!Target()) return;
    if (target_.folder) {
      status_ = "Only notes can be copied";
      return;
    }
    if (!Save()) return;
    const bool edit = Editing();
    const auto copy = workspace_.Duplicate(target_.path);
    query_.clear();
    mode_ = Mode::kList;
    Show(copy);
    if (edit) Edit();
    status_ = "Created " + copy;
  }

  void SyncNow() {
    if (host_.request) host_.request();
    if (!host_.status || host_.status().empty()) {
      status_ = "Sync is not set up for these notes";
    }
  }

  void CopyPath() {
    if (!NoteOpen()) return;
    const auto path =
        HostPath(workspace_.Root(), PathFromUtf8(session_.Id() + ".md"));
    if (host_.copy) host_.copy(path.string());
    status_ = "Path copied";
  }

  // Sends the editor the key that stands for a command.
  void Press(const Event& key) {
    if (EditNote()) editor_->OnEvent(key);
  }
  void Undo() { Press(Event::CtrlZ); }
  void Redo() { Press(Event::CtrlY); }
  void Cut() { Press(Event::CtrlX); }
  void Copy() { Press(Event::CtrlC); }
  void PasteCopied() { Press(Event::CtrlV); }

  void SelectAll() {
    if (EditNote()) editor_->SelectAll();
  }

  template <markdown::Format format>
  void Format() {
    if (EditNote()) editor_->Apply(format);
  }

  void ToggleTask() {
    if (EditNote()) editor_->ToggleTask();
  }

  void TogglePreview() {
    if (!NoteOpen()) return;
    preview_ = Editing() || !preview_;
    scroll_ = 0;
    FocusList();
  }

  void FocusList() {
    if (Editing() && Save()) Leave();
  }

  void Reveal() {
    if (!NoteOpen() || !Save()) return;
    query_.clear();
    mode_ = Mode::kList;
    editor_->SetEditing(false);
    Show(session_.Id());
    list_follow_ = true;
  }

  void FollowLink() {
    if (!NoteOpen()) return;
    // Without a cursor, one of all the links is picked.
    if (!Editing()) return ShowLinks();
    if (!FollowAt(editor_->Cursor())) status_ = "No link at the cursor";
  }

  void Links() {
    if (!NoteOpen() || !Save()) return;
    editor_->SetEditing(false);
    ShowLinks();
  }

  void ToggleSetting(bool Settings::* setting, const char* name) {
    settings_.*setting = !(settings_.*setting);
    SaveSettings(workspace_.Root(), settings_);
    editor_->Configure(settings_);
    status_ = std::string(name) + (settings_.*setting ? " on" : " off");
  }
  void ToggleVim() { ToggleSetting(&Settings::vim_mode, "Vim mode"); }
  void ToggleLive() { ToggleSetting(&Settings::live_preview, "Live preview"); }

  void ToggleMouse() {
    ToggleSetting(&Settings::mouse, "Mouse");
    if (host_.mouse) host_.mouse(settings_.mouse);
    if (!settings_.mouse) status_ += ": the terminal has it";
  }

  void About() {
    if (!Save()) return;
    if (Editing()) Leave();
    mode_ = Mode::kAbout;
  }

  static Element AboutView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const BuildInfo build = AboutBuild();
    std::string libraries;
    for (const auto& library : BundledLibraries()) {
      if (!libraries.empty()) libraries += ", ";
      libraries += library.name + " " + library.version;
    }
    return vbox({text("Mandu'a " + build.version) | bold | color(kAccent),
                 text(""), text("Commit    " + build.commit),
                 text("Build     " + build.type),
                 text("Compiler  " + build.compiler), text(""),
                 text("Libraries") | bold, paragraph(libraries)});
  }

  // A command of this app, with the key that runs it from the list.
  struct Action {
    // What the palette shows.
    const char* keys;
    void (Tui::*run)();
    CommandId id;
    char key;
  };

  static std::span<const Action> Actions() {
    using markdown::Format;
    static constexpr Action table[] = {
        {"Ctrl+N", &Tui::NewNote, CommandId::kNewNote, 'n'},
        {"f", &Tui::NewFolder, CommandId::kNewFolder, 'f'},
        {"Ctrl+S", &Tui::SaveNote, CommandId::kSave, 0},
        {"F2", &Tui::Rename, CommandId::kRename, 'r'},
        {"c", &Tui::Duplicate, CommandId::kDuplicate, 'c'},
        {"d", &Tui::AskTrash, CommandId::kTrash, 'd'},
        {"s", &Tui::SyncNow, CommandId::kSync, 's'},
        {"Ctrl+Q", &Tui::Quit, CommandId::kQuit, 'q'},
        {"Ctrl+Z", &Tui::Undo, CommandId::kUndo, 0},
        {"Ctrl+Y", &Tui::Redo, CommandId::kRedo, 0},
        {"Ctrl+X", &Tui::Cut, CommandId::kCut, 0},
        {"Ctrl+C", &Tui::Copy, CommandId::kCopy, 0},
        {"Ctrl+V", &Tui::PasteCopied, CommandId::kPaste, 0},
        {"Ctrl+A", &Tui::SelectAll, CommandId::kSelectAll, 0},
        {"Ctrl+F", &Tui::StartFind, CommandId::kFind, 0},
        {"/", &Tui::StartSearch, CommandId::kSearch, '/'},
        {"", &Tui::CopyPath, CommandId::kCopyPath, 0},
        {"Ctrl+T 0", &Tui::Format<Format::kText>, CommandId::kText, 0},
        {"Ctrl+T 1", &Tui::Format<Format::kTitle>, CommandId::kTitle, 0},
        {"Ctrl+T 2", &Tui::Format<Format::kSubtitle>, CommandId::kSubtitle, 0},
        {"Ctrl+T 3", &Tui::Format<Format::kSection>, CommandId::kSection, 0},
        {"Ctrl+T b", &Tui::Format<Format::kBold>, CommandId::kBold, 0},
        {"Ctrl+T i", &Tui::Format<Format::kItalic>, CommandId::kItalic, 0},
        {"Ctrl+T k", &Tui::Format<Format::kCode>, CommandId::kCode, 0},
        {"Ctrl+T w", &Tui::Format<Format::kLink>, CommandId::kLink, 0},
        {"Ctrl+T l", &Tui::Format<Format::kBullets>, CommandId::kBullets, 0},
        {"Ctrl+T n", &Tui::Format<Format::kNumbers>, CommandId::kNumbers, 0},
        {"Ctrl+T c", &Tui::Format<Format::kTasks>, CommandId::kTasks, 0},
        {"Ctrl+T q", &Tui::Format<Format::kQuote>, CommandId::kQuote, 0},
        {"Ctrl+T x", &Tui::ToggleTask, CommandId::kToggleTask, 0},
        {">", &Tui::CommandPalette, CommandId::kPalette, '>'},
        {"p", &Tui::TogglePreview, CommandId::kPreview, 'p'},
        {"Esc", &Tui::FocusList, CommandId::kFocusSidebar, 0},
        {"l", &Tui::Links, CommandId::kBacklinks, 'l'},
        {"", &Tui::ToggleLive, CommandId::kLivePreview, 0},
        {",", &Tui::ToggleVim, CommandId::kVim, ','},
        {"m", &Tui::ToggleMouse, CommandId::kMouse, 'm'},
        {"Ctrl+P", &Tui::QuickOpen, CommandId::kQuickOpen, 0},
        {"Ctrl+]", &Tui::FollowLink, CommandId::kFollowLink, 0},
        {"", &Tui::Reveal, CommandId::kReveal, 0},
        {"", &Tui::About, CommandId::kAbout, 0},
    };
    static_assert(HasAllCommands(
        [](CommandId id) {
          return std::count_if(std::begin(table), std::end(table),
                               [id](const Action& action) {
                                 return action.id == id;
                               });
        },
        &CommandInfo::not_in_terminal));
    return table;
  }

  void QuickOpen() { OpenPalette(""); }
  void CommandPalette() { OpenPalette(">"); }

  void OpenPalette(std::string wanted) {
    if (!Save()) return;
    back_ = Editing() ? Mode::kEditor : Mode::kList;
    mode_ = Mode::kPalette;
    status_.clear();
    wanted_ = std::move(wanted);
    line_cursor_ = static_cast<int>(wanted_.size());
    known_ = workspace_.Notes();
    FillPalette();
  }

  void FillPalette() {
    offers_.clear();
    offered_ = 0;
    if (wanted_.starts_with('>')) {
      std::vector<std::string> titles;
      for (const auto& action : Actions()) {
        if (action.id != CommandId::kPalette) {
          titles.emplace_back(CommandTitle(action.id));
        }
      }
      for (const auto& title :
           FuzzyFilter(titles, std::string_view(wanted_).substr(1))) {
        offers_.push_back(
            {Offer::Kind::kCommand, title, title, Named(title)->keys});
      }
      return;
    }
    bool exact = false;
    for (const auto& id : FuzzyFilter(known_, wanted_)) {
      exact = exact || id == wanted_;
      offers_.push_back({Offer::Kind::kNote, id,
                         id.substr(id.find_last_of('/') + 1), FolderOf(id)});
    }
    if (!exact && wanted_.find_first_not_of(' ') != std::string::npos) {
      offers_.push_back(
          {Offer::Kind::kCreate, wanted_, "Create \"" + wanted_ + "\"", ""});
    }
  }

  static const Action* Named(std::string_view title) {
    const auto actions = Actions();
    return &*std::find_if(actions.begin(), actions.end(),
                          [title](const Action& action) {
                            return CommandTitle(action.id) == title;
                          });
  }

  void HandlePalette(Event event) {
    if (event == Event::Escape || event == Event::CtrlP) {
      mode_ = back_;
    } else if (event == Event::ArrowUp) {
      if (offered_ > 0) --offered_;
    } else if (event == Event::ArrowDown) {
      if (offered_ + 1 < offers_.size()) ++offered_;
    } else if (event == Event::Return) {
      Accept(offered_);
    } else {
      const std::string before = wanted_;
      palette_->OnEvent(std::move(event));
      if (wanted_ != before) FillPalette();
    }
  }

  void PointPalette(const ftxui::Mouse& mouse) {
    using ftxui::Mouse;
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return HandlePalette(mouse.button == Mouse::WheelUp ? Event::ArrowUp
                                                          : Event::ArrowDown);
    }
    if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
    if (offers_box_.Contain(mouse.x, mouse.y)) {
      return Accept(offers_top_ +
                    static_cast<std::size_t>(mouse.y - offers_box_.y_min));
    }
    if (!palette_box_.Contain(mouse.x, mouse.y)) mode_ = back_;
  }

  void Accept(std::size_t index) {
    if (index >= offers_.size()) return;
    // By value, as the command may open the palette again.
    const Offer offer = offers_[index];
    mode_ = back_;
    if (offer.kind == Offer::Kind::kCommand) {
      (this->*Named(offer.key)->run)();
    } else if (offer.kind == Offer::Kind::kCreate) {
      CreateNote(offer.key);
    } else {
      query_.clear();
      Show(offer.key);
      Edit();
    }
  }

  Element PaletteView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    auto list = std::make_shared<Placed>([this](const Box& box) {
      offers_box_ = box;
      const auto height =
          static_cast<std::size_t>(std::max(box.y_max - box.y_min + 1, 1));
      offers_top_ = std::min(offers_top_, offered_);
      if (offered_ >= offers_top_ + height) offers_top_ = offered_ - height + 1;
      Elements rows;
      if (offers_.empty()) {
        rows.push_back(text(" Nothing matches") | color(kMuted));
      }
      const auto last = std::min(offers_.size(), offers_top_ + height);
      for (std::size_t i = offers_top_; i < last; ++i) {
        auto row = hbox({text(" " + Printable(offers_[i].label)) | flex_shrink,
                         filler(),
                         text("  " + offers_[i].detail + " ") | color(kMuted)});
        if (i == offered_) row = row | bgcolor(kRaised) | bold;
        rows.push_back(std::move(row));
      }
      return vbox(std::move(rows));
    });
    auto box = vbox({hbox({text(" "), Field(palette_) | flex}), separator(),
                     std::move(list)}) |
               border | size(WIDTH, EQUAL, kPaletteWidth) |
               size(HEIGHT, EQUAL, kPaletteRows + 4) | clear_under |
               reflect(palette_box_);
    return vbox({text(""), hbox({filler(), std::move(box), filler()})});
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
        if (!chosen_.folder) chosen_.path = result->id;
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
    list_follow_ = true;
    session_.Open(id);
    editor_->Load(session_.Contents(), session_.ReadOnly());
  }

  void Relist() {
    entries_ = query_.empty() ? workspace_.Tree() : workspace_.Notes(query_);
    Arrange();
  }

  // Only called while the note is saved, so reopening cannot lose edits.
  void Reload() {
    Relist();
    if (!rows_.empty() && !chosen_.folder && chosen_.path != session_.Id()) {
      return Open(chosen_.path);
    }
    if (rows_.empty()) session_.Close();
    const bool changed = session_.Refresh();
    if (session_.Id().empty()) {
      editor_->Load("", false);
    } else if (changed) {
      LoadAgain();
    }
  }

  void Move(int delta) {
    auto row = static_cast<std::ptrdiff_t>(selected_);
    do {
      row += delta;
      if (row < 0 || row >= std::ssize(rows_)) return;
      // Folders of search results do nothing.
    } while (!query_.empty() && rows_[static_cast<std::size_t>(row)].folder);
    selected_ = static_cast<std::size_t>(row);
    chosen_ = {rows_[selected_].path, rows_[selected_].folder};
    list_follow_ = true;
    if (!chosen_.folder && chosen_.path != session_.Id()) Open(chosen_.path);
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
  ftxui::Component palette_;
  ftxui::Component empty_;
  // What is typed in the palette, the notes it looks in and what it offers.
  std::string wanted_;
  std::vector<std::string> known_;
  std::vector<Offer> offers_;
  std::size_t offered_ = 0;
  std::size_t offers_top_ = 0;
  ftxui::Box offers_box_{0, -1, 0, -1};
  ftxui::Box palette_box_{0, -1, 0, -1};
  // Notes and empty folders, and the rows made of them.
  std::vector<std::string> entries_;
  std::vector<TreeRow> rows_;
  std::set<std::string> collapsed_;
  Item chosen_;
  // What is being renamed or trashed.
  Item target_;
  std::size_t target_notes_ = 0;
  Naming naming_ = Naming::kNote;
  Mode back_ = Mode::kList;
  // What is dragged in the list, and the folder that would receive it.
  std::optional<Item> grabbed_;
  std::optional<std::string> drop_;
  int grabbed_y_ = 0;
  bool moved_ = false;
  std::size_t list_top_ = 0;
  // Whether the list shows the selected note, until the wheel is turned.
  bool list_follow_ = true;
  // Where things were last drawn, to tell what is clicked.
  ftxui::Box list_box_{0, -1, 0, -1};
  std::deque<ftxui::Box> link_boxes_;
  ftxui::Box format_boxes_[std::size(kFormats) + 1];
  PreviewTargets targets_;
  std::chrono::steady_clock::time_point clicked_;
  int clicked_x_ = 0;
  int clicked_y_ = 0;
  bool dragging_ = false;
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
