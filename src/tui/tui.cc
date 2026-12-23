#include "tui/tui.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <iterator>
#include <memory>
#include <numeric>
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
#include <ftxui/screen/string.hpp>

#include "mandua/about.h"
#include "mandua/commands.h"
#include "mandua/edit_session.h"
#include "mandua/files.h"
#include "mandua/markdown.h"
#include "mandua/note_tree.h"
#include "mandua/pane_layout.h"
#include "mandua/settings.h"
#include "mandua/text.h"
#include "mandua/theme.h"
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
  kAbout,
  kSettings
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

// What the settings screen offers, and how each is shown and changed.
struct Option {
  const char* name;
  std::string (*value)(const Settings&);
  void (*change)(Settings&, int step);
};

template <bool Settings::* flag>
constexpr Option Flag(const char* name) {
  return {name,
          [](const Settings& settings) {
            return std::string(settings.*flag ? "on" : "off");
          },
          [](Settings& settings, int) {
            settings.*flag = !(settings.*flag);
          }};
}

constexpr Option kOptions[] = {
    Flag<&Settings::vim_mode>("Vim mode"),
    {"Theme",
     [](const Settings& settings) {
       return std::string(settings.light_theme ? "light" : "dark");
     },
     [](Settings& settings, int) {
       settings.light_theme = !settings.light_theme;
     }},
    {"Accent colour",
     [](const Settings& settings) {
       return settings.accent;
     },
     [](Settings& settings, int step) {
       const auto count = std::ssize(kAccentNames);
       const auto now = std::find(std::begin(kAccentNames),
                                  std::end(kAccentNames), settings.accent) -
                        std::begin(kAccentNames);
       settings.accent = kAccentNames[(now % count + step + count) % count];
     }},
    Flag<&Settings::live_preview>("Live preview"),
    Flag<&Settings::line_numbers>("Line numbers"),
    Flag<&Settings::word_wrap>("Word wrap"),
    {"Tab width",
     [](const Settings& settings) {
       return std::to_string(settings.tab_width);
     },
     [](Settings& settings, int step) {
       const int width =
           step > 0 ? settings.tab_width * 2 : settings.tab_width / 2;
       settings.tab_width = width > 8 ? 2 : width < 2 ? 8 : width;
     }},
    {"Autosave delay (ms)",
     [](const Settings& settings) {
       return std::to_string(settings.autosave_ms);
     },
     [](Settings& settings, int step) {
       settings.autosave_ms =
           std::clamp(settings.autosave_ms + 100 * step, 200, 10000);
     }},
    Flag<&Settings::sidebar_visible>("List beside the editor"),
    Flag<&Settings::mouse>("Mouse"),
    Flag<&Settings::auto_sync>("Automatic sync"),
};

// Gives everything the colours of the theme, where nothing else was chosen.
class Canvas : public ftxui::Node {
 public:
  explicit Canvas(Element child) : Node({std::move(child)}) {}

  void ComputeRequirement() override {
    Node::ComputeRequirement();
    requirement_ = children_[0]->requirement();
  }

  void SetBox(ftxui::Box box) override {
    Node::SetBox(box);
    children_[0]->SetBox(box);
  }

  void Render(ftxui::Screen& screen) override {
    Node::Render(screen);
    for (int y = box_.y_min; y <= box_.y_max; ++y) {
      for (int x = box_.x_min; x <= box_.x_max; ++x) {
        auto& pixel = screen.PixelAt(x, y);
        if (pixel.background_color == ftxui::Color::Default) {
          pixel.background_color = Colours().surface;
        }
        if (pixel.foreground_color == ftxui::Color::Default) {
          // Lines between areas start with these bytes in UTF-8.
          const bool line = pixel.character.starts_with("\xe2\x94") ||
                            pixel.character.starts_with("\xe2\x95");
          pixel.foreground_color = line ? Colours().border : Colours().text;
        }
      }
    }
  }
};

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

// An open note with its editor. Only the one shown can have unsaved text.
struct Tab {
  Tab(Workspace& workspace, std::shared_ptr<Editor> its_editor)
      : session(workspace), editor(std::move(its_editor)) {}
  EditSession session;
  std::shared_ptr<Editor> editor;
  // Otherwise it is the preview, which the next note takes over.
  bool kept = false;
};

class Tui : public ftxui::ComponentBase {
 public:
  Tui(Workspace& workspace, std::function<void()> quit, TuiHost host)
      : workspace_(workspace),
        quit_(std::move(quit)),
        host_(std::move(host)),
        settings_(LoadSettings(workspace.Root())),
        blank_(NewTab()),
        tab_(blank_.get()) {
    ApplyTheme(settings_);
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
         {search_, name_, find_, palette_, empty_}) {
      Add(part);
    }
    Guard([this] {
      Restore();
      Reload();
    });
    if (host_.mouse) host_.mouse(settings_.mouse);
  }

  // Also when the terminal goes away without anybody quitting.
  ~Tui() override {
    Guard([this] {
      if (!quit_done_) Save();
      Remember();
    });
  }
  Tui(const Tui&) = delete;
  Tui& operator=(const Tui&) = delete;

  ftxui::Component ActiveChild() override {
    if (mode_ == Mode::kEditor || mode_ == Mode::kFormat) return tab_->editor;
    if (mode_ == Mode::kSearch) return query_.empty() ? empty_ : search_;
    if (mode_ == Mode::kName) return name_text_.empty() ? empty_ : name_;
    if (mode_ == Mode::kFind) return needle_.empty() ? empty_ : find_;
    if (mode_ == Mode::kPalette) return wanted_.empty() ? empty_ : palette_;
    return nullptr;
  }

  bool Focusable() const override { return true; }

  Element OnRender() override {
    tab_->editor->SetEditing(Editing());
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Element top = text(" Notes") | bold;
    if (mode_ == Mode::kSearch || !query_.empty()) {
      auto search = mode_ == Mode::kSearch ? Field(search_) : search_->Render();
      top = hbox({text(" / ") | color(Colours().accent), search | flex});
    }
    auto sidebar = vbox({top, separator(),
                         std::make_shared<Placed>([this](const Box& box) {
                           return ListView(box);
                         })}) |
                   size(WIDTH, EQUAL, 30);
    const bool listed = settings_.sidebar_visible || !AtText();
    if (!listed) list_box_ = {0, -1, 0, -1};
    Element body = text(entries_.empty() ? "Press n to write your first note"
                                         : "Select a note to read it") |
                   color(Colours().muted) | center;
    const std::string& open = tab_->session.Id();
    if (mode_ == Mode::kAbout) {
      body = AboutView();
    } else if (!open.empty()) {
      if (mode_ == Mode::kLinks) {
        body = LinksView();
      } else if (preview_ && !Editing()) {
        body = PreviewView();
      } else {
        body = tab_->editor->Render();
      }
    }
    auto main = vbox({std::make_shared<Placed>([this](const Box& box) {
                        return TabsView(box);
                      }) | size(HEIGHT, EQUAL, 1),
                      separator(), body | flex});

    Element prompt = text(" " + Printable(status_)) | color(Colours().accent);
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
               color(Colours().muted);
    }
    if (mode_ == Mode::kEditor) {
      keys =
          "Esc back  Ctrl+P open  Ctrl+F find  Ctrl+T format  Ctrl+] link  "
          "Ctrl+Q quit";
      if (!tab_->editor->VimPrompt().empty()) {
        prompt = hbox({text(" " + Printable(tab_->editor->VimPrompt())),
                       text(" ") | inverted});
      } else if (!tab_->editor->Message().empty()) {
        prompt = text(" " + Printable(tab_->editor->Message())) |
                 color(Colours().accent);
      }
    } else if (mode_ == Mode::kFind) {
      prompt = hbox({text(" Find: ") | color(Colours().accent),
                     Field(find_) | flex, text(status_)});
      keys = "⏎ next  ↑↓ previous, next  Esc back to the note";
    } else if (mode_ == Mode::kFormat) {
      // Two rows, so that all of it fits in 80 columns.
      Elements rows[2];
      for (const auto& choice : kFormats) {
        auto& row = rows[&choice - kFormats < std::ssize(kFormats) / 2 ? 0 : 1];
        row.push_back(hbox({text(" " + std::string(1, choice.key)) | bold |
                                color(Colours().accent),
                            text(" " + std::string(choice.name) + " ")}) |
                      reflect(format_boxes_[&choice - kFormats]));
      }
      rows[1].push_back(
          hbox({text(" x") | bold | color(Colours().accent), text(" tick")}) |
          reflect(format_boxes_[std::size(kFormats)]));
      prompt = hbox(std::move(rows[0]));
      hints = hbox(std::move(rows[1]));
    } else if (mode_ == Mode::kLinks) {
      keys = "↑↓ select  ⏎ open  Esc back";
    } else if (mode_ == Mode::kPalette) {
      keys = "type to find a note  > commands  ↑↓ select  ⏎ accept  Esc close";
    } else if (mode_ == Mode::kSettings) {
      keys = "↑↓ select  ←→ ⏎ change  Esc close";
    } else if (mode_ == Mode::kAbout) {
      keys = "any key goes back";
    } else if (mode_ == Mode::kSearch) {
      keys = "type to filter  ↑↓ select  ⏎ keep  Esc clear";
    } else if (mode_ == Mode::kName) {
      const bool rename = naming_ == Naming::kRename;
      const char* label = rename                       ? " New name: "
                          : naming_ == Naming::kFolder ? " New folder: "
                                                       : " New note: ";
      prompt = hbox({text(label) | color(Colours().accent), Field(name_) | flex,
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
    if (!hints) hints = text(" " + keys) | color(Colours().muted);
    auto screen =
        vbox({hbox({text(" Mandu'a ") | bold | color(Colours().accent),
                    text(open.empty() ? "your second brain" : Printable(open)) |
                        color(Colours().muted),
                    filler(),
                    text(host_.status ? Printable(host_.status()) + " "
                                      : std::string()) |
                        color(Colours().muted)}),
              separator(),
              (listed ? hbox({sidebar | bgcolor(Colours().sidebar), separator(),
                              main | flex})
                      : std::move(main)) |
                  flex,
              separator(), hbox({prompt | flex, StateView()}), hints}) |
        border;
    if (mode_ == Mode::kPalette) {
      screen = dbox({std::move(screen), PaletteView()});
    } else if (mode_ == Mode::kSettings) {
      screen = dbox({std::move(screen), SettingsView()});
    }
    return std::make_shared<Canvas>(std::move(screen));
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
           ((mode_ == Mode::kPalette || mode_ == Mode::kSettings) &&
            back_ == Mode::kEditor);
  }

  // Also while something is asked about the note being edited.
  bool AtText() const {
    return Editing() || ((mode_ == Mode::kName || mode_ == Mode::kDelete) &&
                         back_ == Mode::kEditor);
  }

  bool NoteOpen() {
    if (tab_->session.Id().empty()) status_ = "No note is open";
    return !tab_->session.Id().empty();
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
             color(Colours().muted);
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
        row = row | bold | color(Colours().accent) | inverted;
      } else if (entry.folder) {
        row = row | color(Colours().muted);
      } else if (entry.path == tab_->session.Id()) {
        row = row | color(Colours().accent);
      }
      if (drop_ && i != selected_ &&
          (drop_->empty() || entry.path == *drop_ ||
           entry.path.starts_with(*drop_ + "/"))) {
        row = row | bgcolor(Colours().raised);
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
    if (Editing()) chosen_ = {tab_->session.Id(), false};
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
      strayed_ = true;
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
    if (mode_ == Mode::kSettings) return PointSettings(mouse);
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return Wheel(mouse.x, mouse.y,
                   mouse.button == Mouse::WheelDown ? kWheelRows : -kWheelRows);
    }
    if (mouse.motion == Mouse::Released) {
      dragging_ = false;
      tab_->editor->Release();
      return Drop();
    }
    if (mouse.button == Mouse::Middle && mouse.motion == Mouse::Pressed) {
      if (auto* tab = TabAt(mouse.x, mouse.y)) CloseTab(*tab);
      return;
    }
    if (mouse.button != Mouse::Left) return;
    if (mouse.motion == Mouse::Moved) {
      if (dragging_ && mode_ == Mode::kEditor)
        tab_->editor->Drag(mouse.x, mouse.y);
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
    if (auto* tab = TabAt(mouse.x, mouse.y)) {
      if (tab == tab_ && mouse.x == close_x_) return CloseTab(*tab);
      if (tab == tab_ && twice) tab->kept = true;
      return SwitchTo(*tab);
    }
    if (tab_->session.Id().empty()) return;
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
    } else if (tab_->editor->Contains(x, y)) {
      tab_->editor->ScrollRows(rows);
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
    if (item.path != tab_->session.Id()) Open(item.path);
    if (twice) tab_->kept = true;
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
        std::replace(closed_.begin(), closed_.end(), before, after);
        if (auto* tab = TabOf(before)) {
          if (tab->session.Follow(after)) LoadAgain(*tab);
        }
      }
    } else {
      std::vector<std::string> changed;
      if (auto* tab = TabOf(item.path)) {
        const std::string before = tab->session.Contents();
        path = tab->session.Rename(name, &changed);
        if (tab->session.Contents() != before) LoadAgain(*tab);
      } else {
        path = workspace_.Rename(item.path, name, &changed);
      }
      std::replace(closed_.begin(), closed_.end(), item.path, path);
      relinked = changed.size();
    }
    RevealPath(collapsed_, path);
    if (!Editing()) chosen_ = {path, item.folder};
    list_follow_ = true;
    if (Editing()) {
      if (tab_->session.Refresh()) LoadAgain(*tab_);
      Relist();
    } else {
      Reload();
    }
    if (path != item.path) status_ = "Moved to " + path + Relinked(relinked);
  }

  // Shows the note as it now is on disk, without losing the place.
  static void LoadAgain(Tab& tab) {
    tab.editor->Load(tab.session.Contents(), tab.session.ReadOnly(),
                     tab.editor->Cursor());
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
      if (tab_->editor->TickTask(i, targets_.tasks.size())) return SaveTick();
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
    if (mode_ == Mode::kEditor && tab_->editor->PickName(x, y)) return;
    if (!tab_->editor->Contains(x, y)) return;
    LeavePrompt();
    if (mouse.control) {
      const auto at = tab_->editor->PositionAt(x, y);
      if (FollowAt(at)) return;
    }
    if (tab_->editor->TickAt(x, y)) {
      if (!Editing()) SaveTick();
      return;
    }
    dragging_ = true;
    tab_->editor->Press(x, y, twice);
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
    const std::string& text = tab_->editor->Text();
    // Counting again on every frame would be felt in long notes.
    if (counted_ != text) {
      counted_ = text;
      words_ = CountWords(text);
    }
    std::string state = "  ";
    if (!tab_->editor->ModeName().empty()) {
      state += std::string(tab_->editor->ModeName()) + "  ";
    }
    state += tab_->session.ReadOnly() ? "Read-only"
             : Dirty()                ? "Editing"
                                      : "Saved";
    state += "  " + std::to_string(words_) + (words_ == 1 ? " word" : " words");
    return ftxui::text(state + "  " + tab_->editor->Place() + " ") |
           ftxui::color(Colours().muted);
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
    const std::string code = event.input();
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
    if (mode_ == Mode::kSettings) return HandleSettings(event);
    if (event == Event::CtrlP) return QuickOpen();
    if (event == Event::CtrlW) return CloseCurrent();
    if (event == Event::CtrlB) return ToggleSidebar();
    if (code == "\x1b[6;5~" || code == "\x1b[1;3C") return NextTab();
    if (code == "\x1b[5;5~" || code == "\x1b[1;3D") return PreviousTab();
    if (code.size() == 2 && code[0] == '\x1b' && code[1] >= '1' &&
        code[1] <= '9') {
      const auto index = static_cast<std::size_t>(code[1] - '1');
      if (index < tabs_.size()) SwitchTo(*tabs_[index]);
      return;
    }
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
    for (const auto& link : workspace_.Backlinks(tab_->session.Id())) {
      links_.push_back({link.id + ": " + link.text, link.id, true});
    }
    for (const auto& link : workspace_.Links(tab_->session.Id())) {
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
    const auto id = workspace_.OpenLink(tab_->session.Id(), target);
    query_.clear();
    Show(id);
    if (edit) {
      tab_->kept = true;
      Edit();
    }
    if (status_.empty()) status_ = "Opened " + id;
  }

  bool FollowAt(std::size_t position) {
    for (const auto& link : FindWikiLinks(tab_->editor->Text())) {
      if (position >= link.begin && position < link.end) {
        Follow(link.target);
        return true;
      }
    }
    return false;
  }

  // Selects a note in the list and opens it from its start.
  void Show(const std::string& id) {
    if (id != tab_->session.Id()) Open(id);
    RevealPath(collapsed_, id);
    chosen_ = {id, false};
    Reload();
  }

  void Edit() {
    if (tab_->session.Id().empty()) return;
    mode_ = Mode::kEditor;
    // Before any key arrives, as several can come between two frames.
    tab_->editor->SetEditing(true);
    status_ = tab_->session.ReadOnly() ? "Read-only: not a text note" : "";
    // A folder may have been selected while this note was shown.
    if (chosen_.folder || chosen_.path != tab_->session.Id()) {
      RevealPath(collapsed_, tab_->session.Id());
      Arrange();
    }
  }

  void Leave() {
    mode_ = Mode::kList;
    tab_->editor->SetEditing(false);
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
        if (i == link_) row = row | color(Colours().accent) | inverted | focus;
        rows.push_back(row | reflect(link_boxes_[i]));
      }
      if (rows.size() == before) {
        rows.push_back(text("   Nothing") | color(Colours().muted));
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
      } else if (!rows_.empty()) {
        if (chosen_.path != tab_->session.Id()) Open(chosen_.path);
        tab_->kept = true;
        Edit();
      }
    } else if (event == Event::Tab || event == Event::TabReverse) {
      event == Event::Tab ? NextTab() : PreviousTab();
    } else if (event == Event::F2) {
      Rename();
    } else if (event == Event::Delete) {
      AskTrash();
    } else if (event == Event::PageDown && preview_) {
      ScrollPreview(PageStep());
    } else if (event == Event::PageUp && preview_) {
      ScrollPreview(-PageStep());
    } else if (event == Event::PageDown || event == Event::PageUp) {
      tab_->editor->Scroll(event == Event::PageDown ? 1 : -1);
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
    RefreshOthers();
    // The listed links may no longer be right.
    if (mode_ == Mode::kLinks) mode_ = Mode::kList;
    if (mode_ == Mode::kList || mode_ == Mode::kSearch) return Reload();
    const std::string id = tab_->session.Id();
    const bool changed = tab_->session.Refresh();
    Relist();
    if (!id.empty() && tab_->session.Id().empty()) {
      mode_ = Mode::kList;
      Drop(*tab_);
      strayed_ = strayed_ && tabs_.empty();
      Reload();
      status_ = "Removed elsewhere: " + id;
    } else if (changed) {
      LoadAgain(*tab_);
      tab_->editor->SetEditing(Editing());
    }
  }

  void HandleEditor(const Event& event) {
    status_.clear();
    if (event == kFollow) {
      FollowLink();
    } else if (event == Event::CtrlS) {
      SaveNote();
    } else if (event == Event::CtrlT) {
      if (!tab_->session.ReadOnly()) mode_ = Mode::kFormat;
    } else if (!tab_->editor->OnEvent(event) && event == Event::Escape) {
      if (Save()) Leave();
    }
    // Only now, as the editor that asked goes away with its tab.
    if (std::exchange(closing_, false)) CloseCurrent();
  }

  void HandleFormat(const Event& event) {
    const std::string& key = event.input();
    PickFormat(event.is_character() && key.size() == 1 ? key[0] : '\0');
  }

  void PickFormat(char key) {
    mode_ = Mode::kEditor;
    if (key == 'x') return tab_->editor->ToggleTask();
    for (const auto& choice : kFormats) {
      if (key == choice.key) return tab_->editor->Apply(choice.format);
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
    const bool found = tab_->editor->Find(needle_, forward, stay);
    status_ = found ? "" : "Not found ";
  }

  void Paste(std::string text) {
    if (mode_ == Mode::kEditor) return tab_->editor->Paste(text);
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
    if (parsed_ != tab_->editor->Text()) {
      parsed_ = tab_->editor->Text();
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
    tab_->kept = true;
    Edit();
    tab_->editor->SetCursor(tab_->editor->Text().size());
    status_ = "Created " + id;
  }

  // What a command about notes means: the one being edited, or the selection.
  bool Target() {
    target_ = Editing() ? Item{tab_->session.Id(), false} : chosen_;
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
    tab_->editor->SetEditing(false);
    const std::string path = target_.path;
    if (target_.folder) {
      workspace_.TrashFolder(path);
      for (std::size_t i = tabs_.size(); i-- > 0;) {
        if (i < tabs_.size() &&
            tabs_[i]->session.Id().starts_with(path + "/")) {
          Drop(*tabs_[i]);
        }
      }
    } else {
      if (!workspace_.Trash(path)) return;
      if (auto* tab = TabOf(path)) Drop(*tab);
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
      status_ = "Saved " + tab_->session.Id();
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
    tab_->kept = true;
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
        HostPath(workspace_.Root(), PathFromUtf8(tab_->session.Id() + ".md"));
    if (host_.copy) host_.copy(path.string());
    status_ = "Path copied";
  }

  // Sends the editor the key that stands for a command.
  void Press(const Event& key) {
    if (EditNote()) tab_->editor->OnEvent(key);
  }
  void Undo() { Press(Event::CtrlZ); }
  void Redo() { Press(Event::CtrlY); }
  void Cut() { Press(Event::CtrlX); }
  void Copy() { Press(Event::CtrlC); }
  void PasteCopied() { Press(Event::CtrlV); }

  void SelectAll() {
    if (EditNote()) tab_->editor->SelectAll();
  }

  template <markdown::Format format>
  void Format() {
    if (EditNote()) tab_->editor->Apply(format);
  }

  void ToggleTask() {
    if (EditNote()) tab_->editor->ToggleTask();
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
    tab_->editor->SetEditing(false);
    Show(tab_->session.Id());
    list_follow_ = true;
  }

  void FollowLink() {
    if (!NoteOpen()) return;
    // Without a cursor, one of all the links is picked.
    if (!Editing()) return ShowLinks();
    if (!FollowAt(tab_->editor->Cursor())) status_ = "No link at the cursor";
  }

  void Links() {
    if (!NoteOpen() || !Save()) return;
    tab_->editor->SetEditing(false);
    ShowLinks();
  }

  void ToggleSetting(bool Settings::* setting, const char* name) {
    ChangeSettings([setting](Settings& settings) {
      settings.*setting = !(settings.*setting);
    });
    status_ = std::string(name) + (settings_.*setting ? " on" : " off");
  }
  void ToggleVim() { ToggleSetting(&Settings::vim_mode, "Vim mode"); }
  void ToggleLive() { ToggleSetting(&Settings::live_preview, "Live preview"); }

  void ToggleTheme() { ToggleSetting(&Settings::light_theme, "Light theme"); }
  void ToggleSidebar() {
    ToggleSetting(&Settings::sidebar_visible, "List beside the editor");
  }

  // Changes only what was asked for, whatever the desktop stored meanwhile.
  template <typename Change>
  void ChangeSettings(Change change) {
    settings_ = LoadSettings(workspace_.Root());
    const bool mouse = settings_.mouse;
    const bool auto_sync = settings_.auto_sync;
    change(settings_);
    SaveSettings(workspace_.Root(), settings_);
    ApplyTheme(settings_);
    blank_->editor->Configure(settings_);
    for (const auto& tab : tabs_) tab->editor->Configure(settings_);
    if (host_.mouse && settings_.mouse != mouse) host_.mouse(settings_.mouse);
    if (host_.auto_sync && settings_.auto_sync != auto_sync) {
      host_.auto_sync(settings_.auto_sync);
    }
  }

  void OpenSettings() {
    back_ = Editing() ? Mode::kEditor : Mode::kList;
    mode_ = Mode::kSettings;
    status_.clear();
    option_ = 0;
  }

  void HandleSettings(const Event& event) {
    if (event == Event::Escape || event == Event::Character('q')) {
      mode_ = back_;
    } else if (event == Event::ArrowUp || event == Event::Character('k')) {
      if (option_ > 0) --option_;
    } else if (event == Event::ArrowDown || event == Event::Character('j')) {
      if (option_ + 1 < std::size(kOptions)) ++option_;
    } else if (event == Event::ArrowRight || event == Event::Return ||
               event == Event::Character(' ')) {
      ChangeOption(1);
    } else if (event == Event::ArrowLeft) {
      ChangeOption(-1);
    }
  }

  void ChangeOption(int step) {
    ChangeSettings([&](Settings& settings) {
      kOptions[option_].change(settings, step);
    });
  }

  void PointSettings(const ftxui::Mouse& mouse) {
    using ftxui::Mouse;
    if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
    if (offers_box_.Contain(mouse.x, mouse.y)) {
      const auto row =
          offers_top_ + static_cast<std::size_t>(mouse.y - offers_box_.y_min);
      if (row >= std::size(kOptions)) return;
      option_ = row;
      return ChangeOption(1);
    }
    if (!palette_box_.Contain(mouse.x, mouse.y)) mode_ = back_;
  }

  Element SettingsView() {
    std::vector<Offer> rows;
    for (const auto& option : kOptions) {
      rows.push_back({Offer::Kind::kCommand, "", option.name,
                      "‹ " + option.value(settings_) + " ›"});
    }
    return Overlay(ftxui::text("Settings") | ftxui::bold, std::move(rows),
                   option_);
  }

  void ToggleMouse() {
    ToggleSetting(&Settings::mouse, "Mouse");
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
    return vbox(
        {text("Mandu'a " + build.version) | bold | color(Colours().accent),
         text(""), text("Commit    " + build.commit),
         text("Build     " + build.type), text("Compiler  " + build.compiler),
         text(""), text("Libraries") | bold, paragraph(libraries)});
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
        {"Ctrl+W", &Tui::CloseCurrent, CommandId::kCloseTab, 'w'},
        {"", &Tui::CloseOthers, CommandId::kCloseOthers, 0},
        {"", &Tui::CloseRight, CommandId::kCloseRight, 0},
        {"", &Tui::CloseAll, CommandId::kCloseAll, 0},
        {"t", &Tui::Reopen, CommandId::kReopen, 't'},
        {"Alt+→", &Tui::NextTab, CommandId::kNextTab, 0},
        {"Alt+←", &Tui::PreviousTab, CommandId::kPreviousTab, 0},
        {"Ctrl+B", &Tui::ToggleSidebar, CommandId::kToggleSidebar, 'b'},
        {"", &Tui::ToggleTheme, CommandId::kTheme, 0},
        {",", &Tui::OpenSettings, CommandId::kSettings, ','},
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
        {"", &Tui::ToggleVim, CommandId::kVim, 0},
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
      tab_->kept = true;
      Edit();
    }
  }

  Element PaletteView() { return Overlay(Field(palette_), offers_, offered_); }

  // A box over the screen with a heading and rows, one of them selected.
  Element Overlay(Element heading, std::vector<Offer> offers,
                  std::size_t selected) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    auto list = std::make_shared<Placed>([this, offers = std::move(offers),
                                          selected](const Box& box) {
      offers_box_ = box;
      const auto height =
          static_cast<std::size_t>(std::max(box.y_max - box.y_min + 1, 1));
      offers_top_ = std::min(offers_top_, selected);
      if (selected >= offers_top_ + height) offers_top_ = selected - height + 1;
      Elements rows;
      if (offers.empty()) {
        rows.push_back(text(" Nothing matches") | color(Colours().muted));
      }
      const auto last = std::min(offers.size(), offers_top_ + height);
      for (std::size_t i = offers_top_; i < last; ++i) {
        auto row = hbox({text(" " + Printable(offers[i].label)) | flex_shrink,
                         filler(),
                         text("  " + Printable(offers[i].detail) + " ") |
                             color(Colours().muted)});
        if (i == selected) row = row | bgcolor(Colours().raised) | bold;
        rows.push_back(std::move(row));
      }
      return vbox(std::move(rows));
    });
    auto box = vbox({hbox({text(" "), std::move(heading) | flex}), separator(),
                     std::move(list)}) |
               border | size(WIDTH, EQUAL, kPaletteWidth) |
               size(HEIGHT, EQUAL, kPaletteRows + 4) |
               bgcolor(Colours().sidebar) | clear_under | reflect(palette_box_);
    return vbox({text(""), hbox({filler(), std::move(box), filler()})});
  }

  void Quit() {
    if (Save() || quit_armed_) {
      quit_done_ = true;
      return quit_();
    }
    quit_armed_ = true;
    status_ += " - Ctrl+Q again discards your edits";
  }

  bool Dirty() const {
    return !tab_->session.Id().empty() && !tab_->session.ReadOnly() &&
           tab_->editor->Text() != tab_->session.Contents();
  }

  bool Save() {
    if (!Dirty()) return true;
    try {
      const auto result = tab_->session.Save(tab_->editor->Text());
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

  // Shows a note, in the preview tab unless it has a tab already. The note
  // shown before is taken to be saved.
  void Open(const std::string& id) {
    if (auto* tab = TabOf(id)) return Activate(*tab);
    auto tab = NewTab();
    if (!tab->session.Open(id)) return;
    LoadAgain(*tab);
    const auto preview =
        std::find_if(tabs_.begin(), tabs_.end(), [](const auto& candidate) {
          return !candidate->kept;
        });
    Tab& opened = *tab;
    if (preview == tabs_.end()) {
      tabs_.push_back(std::move(tab));
    } else {
      opened.editor->Inherit(*(*preview)->editor);
      const bool shown = preview->get() == tab_;
      (*preview)->editor->Detach();
      *preview = std::move(tab);
      if (shown) tab_ = &opened;
    }
    Activate(opened);
  }

  // Its editor hears from the terminal only while its tab is shown.
  std::unique_ptr<Tab> NewTab() {
    EditorHost callbacks;
    callbacks.names = [this] {
      return workspace_.LinkNames(tab_->session.Id());
    };
    callbacks.copy = [this](const std::string& text) {
      if (host_.copy) host_.copy(text);
    };
    callbacks.changed = [this] {
      tab_->kept = true;
      if (host_.schedule) host_.schedule(settings_.autosave_ms);
    };
    callbacks.act = [this](VimResult::Action action) {
      if (Save()) closing_ = action == VimResult::Action::kClose;
    };
    auto tab = std::make_unique<Tab>(
        workspace_, ftxui::Make<Editor>(settings_, std::move(callbacks)));
    Add(tab->editor);
    return tab;
  }

  Tab* TabOf(const std::string& id) {
    for (const auto& tab : tabs_) {
      if (tab->session.Id() == id) return tab.get();
    }
    return nullptr;
  }

  void Activate(Tab& tab) {
    if (&tab != tab_) {
      tab_->editor->SetEditing(false);
      tab.editor->Inherit(*tab_->editor);
      tab_ = &tab;
    }
    scroll_ = 0;
    list_follow_ = true;
    strayed_ = false;
    if (tab.session.Refresh()) {
      if (tab.session.Id().empty()) return Drop(tab);
      LoadAgain(tab);
    }
    tab.editor->SetEditing(Editing());
  }

  // Takes a tab away, and shows its neighbour if it was the one shown.
  void Drop(Tab& tab) {
    const auto at =
        std::find_if(tabs_.begin(), tabs_.end(), [&](const auto& candidate) {
          return candidate.get() == &tab;
        });
    if (at == tabs_.end()) return;
    const auto index = static_cast<std::size_t>(at - tabs_.begin());
    // Kept until its successor has taken over the registers.
    const auto gone = std::move(*at);
    tabs_.erase(at);
    if (tab_ == gone.get()) {
      Tab& next =
          tabs_.empty() ? *blank_ : *tabs_[std::min(index, tabs_.size() - 1)];
      Activate(next);
    }
    gone->editor->Detach();
  }

  // Follows changes to the notes that are not shown.
  void RefreshOthers() {
    for (std::size_t i = tabs_.size(); i-- > 0;) {
      Tab& tab = *tabs_[i];
      if (&tab == tab_ || !tab.session.Refresh()) continue;
      if (tab.session.Id().empty()) {
        Drop(tab);
      } else {
        LoadAgain(tab);
      }
    }
  }

  // Selects the note shown, after another tab came forward.
  void ShowTab() {
    if (tab_->session.Id().empty()) {
      if (Editing() || mode_ == Mode::kLinks) mode_ = Mode::kList;
    } else {
      chosen_ = {tab_->session.Id(), false};
      if (mode_ == Mode::kLinks) mode_ = Mode::kList;
    }
    Arrange();
    strayed_ = false;
  }

  void SwitchTo(Tab& tab) {
    if (!Save()) return;
    if (mode_ == Mode::kFind || mode_ == Mode::kFormat) mode_ = Mode::kEditor;
    Activate(tab);
    ShowTab();
  }

  void StepTab(std::ptrdiff_t step) {
    const auto count = std::ssize(tabs_);
    for (std::ptrdiff_t i = 0; i < count; ++i) {
      if (tabs_[static_cast<std::size_t>(i)].get() != tab_) continue;
      return SwitchTo(
          *tabs_[static_cast<std::size_t>((i + step + count) % count)]);
    }
  }
  void NextTab() { StepTab(1); }
  void PreviousTab() { StepTab(-1); }

  void CloseTab(Tab& tab) {
    if (!Save()) return;
    if (mode_ == Mode::kFind || mode_ == Mode::kFormat) mode_ = Mode::kEditor;
    closed_.push_back(tab.session.Id());
    Drop(tab);
    ShowTab();
  }

  void CloseCurrent() {
    if (NoteOpen()) CloseTab(*tab_);
  }

  // Closes the tabs from an index on, except the one shown.
  void CloseFrom(std::size_t first) {
    if (!NoteOpen() || !Save()) return;
    for (std::size_t i = tabs_.size(); i-- > first;) {
      if (tabs_[i].get() == tab_) continue;
      closed_.push_back(tabs_[i]->session.Id());
      Drop(*tabs_[i]);
    }
  }
  void CloseOthers() { CloseFrom(0); }

  void CloseRight() {
    std::size_t first = 0;
    while (first < tabs_.size() && tabs_[first].get() != tab_) ++first;
    CloseFrom(first);
  }

  void CloseAll() {
    CloseOthers();
    if (tabs_.size() == 1) CloseCurrent();
  }

  void Reopen() {
    if (!Save()) return;
    while (!closed_.empty()) {
      const std::string id = std::move(closed_.back());
      closed_.pop_back();
      if (TabOf(id) != nullptr || !workspace_.Read(id)) continue;
      Open(id);
      tab_->kept = true;
      return ShowTab();
    }
    status_ = "No closed tab to reopen";
  }

  void Restore() {
    const Session session = LoadSession(workspace_.Root());
    const auto notes = OpenNotes(session.layout);
    for (const auto& id : notes) {
      // One that cannot be read must not keep the others closed.
      Guard([&] {
        if (TabOf(id) != nullptr) return;
        Open(id);
        if (auto* tab = TabOf(id)) tab->kept = notes.size() > 1;
      });
    }
    if (auto* tab = TabOf(session.focused)) Activate(*tab);
    if (!tab_->session.Id().empty()) chosen_ = {tab_->session.Id(), false};
  }

  // Stores the open notes, if they are not what is stored already.
  void Remember() {
    std::vector<std::string> notes;
    for (const auto& tab : tabs_) {
      if (tab->kept || tabs_.size() == 1) notes.push_back(tab->session.Id());
    }
    std::string shown = tab_->session.Id();
    if (std::find(notes.begin(), notes.end(), shown) == notes.end()) {
      shown = notes.empty() ? "" : notes.back();
    }
    const Session before = LoadSession(workspace_.Root());
    const Session after = WithNotes(before, notes, shown);
    if (after != before) SaveSession(workspace_.Root(), after);
  }

  std::string TabLabel(const Tab& tab) const {
    const std::string& id = tab.session.Id();
    const bool dirty = &tab == tab_ && Dirty();
    return " " + Printable(id.substr(id.find_last_of('/') + 1)) +
           (dirty ? " ●" : "") + (&tab == tab_ ? " × " : " ");
  }

  Element TabsView(const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    tab_boxes_.clear();
    close_x_ = -1;
    if (tabs_.empty()) return text("");
    // The ends are left for the signs that there are more.
    const int room = box.x_max - box.x_min - 1;
    std::size_t shown = 0;
    while (tabs_[shown].get() != tab_) ++shown;
    std::vector<int> widths;
    for (const auto& tab : tabs_) {
      widths.push_back(string_width(TabLabel(*tab)));
    }
    first_tab_ = std::min(first_tab_, shown);
    const auto width = [&](std::size_t from, std::size_t to) {
      return std::accumulate(widths.begin() + static_cast<std::ptrdiff_t>(from),
                             widths.begin() + static_cast<std::ptrdiff_t>(to),
                             0);
    };
    while (first_tab_ < shown && width(first_tab_, shown + 1) > room) {
      ++first_tab_;
    }
    while (first_tab_ > 0 && width(first_tab_ - 1, tabs_.size()) <= room) {
      --first_tab_;
    }
    Elements row{text(first_tab_ > 0 ? "‹" : " ") | color(Colours().muted)};
    int x = box.x_min + 1;
    for (std::size_t i = first_tab_; i < tabs_.size(); ++i) {
      const int end = std::min(x + widths[i] - 1, box.x_max - 1);
      if (end - x < std::min(widths[i] - 1, 3)) break;
      auto label = text(TabLabel(*tabs_[i])) | size(WIDTH, EQUAL, end - x + 1);
      if (!tabs_[i]->kept) label = label | italic;
      if (tabs_[i].get() == tab_) {
        label =
            label | bold | color(Colours().accent) | bgcolor(Colours().raised);
        close_x_ = x + widths[i] - 2;
      } else {
        label = label | color(Colours().muted);
      }
      row.push_back(std::move(label));
      tab_boxes_.push_back({x, end, box.y_min, box.y_min});
      x = end + 1;
    }
    if (first_tab_ + tab_boxes_.size() < tabs_.size()) {
      row.push_back(filler());
      row.push_back(text("›") | color(Colours().muted));
    }
    return hbox(std::move(row));
  }

  Tab* TabAt(int x, int y) {
    for (std::size_t i = 0; i < tab_boxes_.size(); ++i) {
      if (tab_boxes_[i].Contain(x, y) && first_tab_ + i < tabs_.size()) {
        return tabs_[first_tab_ + i].get();
      }
    }
    return nullptr;
  }

  void Relist() {
    entries_ = query_.empty() ? workspace_.Tree() : workspace_.Notes(query_);
    Arrange();
  }

  // Only called while the note is saved, so reopening cannot lose edits.
  void Reload() {
    Relist();
    if (std::exchange(strayed_, false) && !chosen_.folder) {
      return Open(chosen_.path);
    }
    if (!tab_->session.Refresh()) return;
    if (tab_->session.Id().empty()) {
      Drop(*tab_);
    } else {
      LoadAgain(*tab_);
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
    if (!chosen_.folder && chosen_.path != tab_->session.Id())
      Open(chosen_.path);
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
  // Stands in when no note is open.
  std::unique_ptr<Tab> blank_;
  std::vector<std::unique_ptr<Tab>> tabs_;
  Tab* tab_;
  std::vector<std::string> closed_;
  // Where the tabs were last drawn, from the first that fitted.
  std::vector<ftxui::Box> tab_boxes_;
  std::size_t first_tab_ = 0;
  int close_x_ = -1;
  bool closing_ = false;
  bool quit_done_ = false;
  // Whether the selection moved by itself, away from the note shown.
  bool strayed_ = false;
  std::size_t option_ = 0;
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
