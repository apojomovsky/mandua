#include "terminal/tui.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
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
#include "mandua/copy.h"
#include "mandua/date_picker.h"
#include "mandua/dates.h"
#include "mandua/edit_session.h"
#include "mandua/files.h"
#include "mandua/finder.h"
#include "mandua/fuzzy.h"
#include "mandua/language.h"
#include "mandua/markdown.h"
#include "mandua/note_history.h"
#include "mandua/note_names.h"
#include "mandua/note_order.h"
#include "mandua/note_search.h"
#include "mandua/note_tree.h"
#include "mandua/note_versions.h"
#include "mandua/notes_folder.h"
#include "mandua/pane_layout.h"
#include "mandua/pdf.h"
#include "mandua/recent_notes.h"
#include "mandua/recovery_sheet.h"
#include "mandua/saving_pause.h"
#include "mandua/settings.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/setup.h"
#include "mandua/sync/status.h"
#include "mandua/tasks_view.h"
#include "mandua/text.h"
#include "mandua/theme.h"
#include "mandua/trash_period.h"
#include "mandua/wiki_links.h"

#include "terminal/colours.h"
#include "terminal/devices_panel.h"
#include "terminal/editor.h"
#include "terminal/folder.h"
#include "terminal/panes.h"
#include "terminal/preview.h"
#include "terminal/setup_panel.h"
#include "terminal/table_panel.h"
#include "terminal/task_panel.h"
#include "terminal/trash_panel.h"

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
  // What is wrong with the synchronization.
  kTrouble,
  kDiagram,
  kSettings,
  kSetup,
  kDevices,
  kTrash,
  kFiles,
  kMenu,
  kDate,
  kTable,
  // The home, or the tasks.
  kBoard,
  // Which list a task goes to.
  kLists,
  // In which order notes are.
  kOrders,
  // Where a note goes.
  kFolders
};

// What `Ctrl+T` offers, by the key that picks it.
struct FormatKey {
  CommandId id;
  char key;
  markdown::Format format;
};
constexpr FormatKey kFormats[] = {
    {CommandId::kText, '0', markdown::Format::kText},
    {CommandId::kTitle, '1', markdown::Format::kTitle},
    {CommandId::kSubtitle, '2', markdown::Format::kSubtitle},
    {CommandId::kSection, '3', markdown::Format::kSection},
    {CommandId::kBold, 'b', markdown::Format::kBold},
    {CommandId::kItalic, 'i', markdown::Format::kItalic},
    {CommandId::kBullets, 'l', markdown::Format::kBullets},
    {CommandId::kNumbers, 'n', markdown::Format::kNumbers},
    {CommandId::kTasks, 'c', markdown::Format::kTasks},
    {CommandId::kQuote, 'q', markdown::Format::kQuote},
    {CommandId::kCode, 'k', markdown::Format::kCode},
    {CommandId::kLink, 'w', markdown::Format::kLink},
};

// Terminals send this byte for Ctrl+].
const Event kFollow = Event::Special("\x1d");
const Event kMenuKey = Event::Special("\x1bm");
const Event kReadKey = Event::Special("\x1bp");
// Around what is pasted into the terminal.
// Ctrl+Shift+P, for the terminals that tell it from Ctrl+P, and F1.
bool AsksForCommands(const Event& event) {
  const auto& code = event.input();
  return event == Event::F1 || code == "\x1b[112;6u" || code == "\x1b[80;6u" ||
         code == "\x1b[27;6;80~" || code == "\x1b[27;6;112~";
}

// In the row to replace, as terminals do not send Ctrl+Enter.
const Event kAltA = Event::Special(
    "\x1b"
    "a");
// Alt with the left and right arrows.
constexpr std::string_view kBackKey = "\x1b[1;3D";
constexpr std::string_view kForwardKey = "\x1b[1;3C";

// Alt+Home, as terminals write it.
bool IsHomeKey(const std::string& code) {
  return code == "\x1b[1;3H" || code == "\x1b\x1b[H" || code == "\x1b\x1b[1~" ||
         code == "\x1b[1;3~";
}

const Event kPasteBegin = Event::Special("\x1b[200~");
const Event kPasteEnd = Event::Special("\x1b[201~");

// One row of the links of a note.
struct LinkRow {
  std::string label;
  std::string target;
  // Line of the note that has the link, from 1, if it is to the open one.
  std::size_t line = 0;
};

// A note or folder of the sidebar.
struct Item {
  std::string path;
  bool folder = false;
  // Which of the rows of its note, in what a search found.
  std::size_t line = 0;
};

// A row of the list: of the folders, or of what a search found.
struct ListRow : TreeRow {
  std::size_t line = 0;
  std::optional<std::size_t> at = {};
  // What matches in the name or the line.
  std::vector<Span> marks = {};
  // The folder, told beside the name.
  std::string inside = {};
};

// What a name is asked for.
enum class Naming {
  kNote,
  kFolder,
  kRename,
  kCommand,
  kExport,
  kSaveCopy,
  kBringBack,
  kTask,
  kList,
  kOpen
};

std::string FolderOf(const std::string& path) {
  const auto slash = path.find_last_of('/');
  return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::string Notes(std::size_t count) {
  return Trn(count, "{0} note", "{0} notes");
}

std::string Relinked(std::size_t notes) {
  return notes == 0 ? "" : Tr(", updated links in {0}", Notes(notes));
}

// Rows that the wheel moves by.
constexpr int kWheelRows = 3;
constexpr auto kDoubleClick = std::chrono::milliseconds(400);

// A row of the palette.
struct Offer {
  enum class Kind {
    kNote,
    kCreate,
    kCommand,
    kFolder,
    kFile,
    kHeading,
    kList,
    kMore
  };
  Kind kind = Kind::kNote;
  // Note, new name, command title or file name.
  std::string key;
  std::string label;
  std::string detail;
  // What matches in the label.
  std::vector<Span> marks = {};
  // The line found in a note, if it was found by its text, and where.
  MarkedText line = {};
  std::optional<std::size_t> at = {};
};

// The first bytes of a text that fit in some columns.
std::size_t Fitting(std::string_view text, int columns) {
  std::size_t end = 0;
  int used = 0;
  while (end < text.size()) {
    std::size_t next = end + 1;
    while (next < text.size() &&
           (static_cast<unsigned char>(text[next]) & 0xc0U) == 0x80U) {
      ++next;
    }
    used += ftxui::string_width(std::string(text.substr(end, next - end)));
    if (used > columns) break;
    end = next;
  }
  return end;
}

// Fills a text up to some columns.
std::string Pad(std::string text, int columns) {
  const int missing = columns - ftxui::string_width(text);
  return text.append(static_cast<std::size_t>(std::max(missing, 0)), ' ');
}

// Cuts a text to some columns, saying so.
std::string Shorten(const std::string& text, int columns) {
  if (ftxui::string_width(text) <= columns) return text;
  return text.substr(0, Fitting(text, columns - 1)) + "…";
}

// Cuts the middle of a name to some columns, as its end often tells it from
// others.
MarkedText ShortenName(MarkedText name, int columns) {
  auto& text = name.text;
  if (ftxui::string_width(text) <= columns) return name;
  const std::size_t begin = Fitting(text, columns / 2);
  const int left = columns - 1 - ftxui::string_width(text.substr(0, begin));
  std::size_t end = begin;
  while (end < text.size() && ftxui::string_width(text.substr(end)) > left) {
    end += std::max<std::size_t>(Fitting(std::string_view(text).substr(end), 1),
                                 1);
  }
  const std::string_view cut = "…";
  name.marks = CutMarks(name.marks, {begin, end}, cut.size());
  text.replace(begin, end - begin, cut);
  return name;
}

// The row that Enter acts on, in what floats over the note.
ftxui::Decorator Picked() {
  if (UsedPalette() != Palette::kTheme) return ftxui::inverted;
  return ftxui::bgcolor(Colours().selection) | ftxui::color(Colours().bright);
}

// The row of the list while the keys go to the note.
ftxui::Decorator Quiet() {
  return UsedPalette() == Palette::kTheme ? Picked() : ftxui::underlined;
}

// The date of a task. Without colours a word says that it is late, unless it
// is there already.
std::string WhenOf(const TaskRow& row) {
  const std::string when = Printable(row.when);
  if (!row.overdue || UsedPalette() != Palette::kNone) return when;
  const std::string word = Tr("Overdue {0}", "");
  return when.starts_with(word) ? when : Tr("Overdue {0}", when);
}

// Appends a text cut to some columns, with what matches in the accent colour.
// Returns the columns left.
int AddMarked(ftxui::Elements& row, const MarkedText& marked, int columns,
              const ftxui::Color& colour) {
  const std::string text = Printable(marked.text);
  const std::size_t end = Fitting(text, columns);
  const auto add = [&](std::size_t from, std::size_t to,
                       const ftxui::Color& its) {
    to = std::min(to, end);
    if (from >= to) return;
    const std::string piece = text.substr(from, to - from);
    columns -= ftxui::string_width(piece);
    row.push_back(ftxui::text(piece) | ftxui::color(its));
  };
  std::size_t at = 0;
  for (const auto& mark : marked.marks) {
    add(at, mark.begin, colour);
    add(mark.begin, mark.end, Colours().accent);
    at = mark.end;
  }
  add(at, text.size(), colour);
  return columns;
}

constexpr int kPaletteWidth = 56;
// The longest name of a note in a tab.
constexpr int kTabColumns = 30;
constexpr int kPaletteRows = 12;
// The form for a date alone, and what a terminal needs to add the calendar.
constexpr int kDateWidth = 44;
constexpr int kCalendarWidth = 60;
// The note selected in the palette shows beside it if it gets this much.
constexpr int kPeekColumns = 32;
constexpr int kMostPeekColumns = 64;
// Smallest parts of a note shown beside its source.
constexpr int kBesideColumns = 18;
constexpr int kBesideRows = 4;

// Where something dragged would go, and the shape it would have there.
struct Landing {
  Pane* pane = nullptr;
  DropZone zone = DropZone::kCenter;
  // Before which tab.
  std::size_t index = 0;
  ftxui::Box box{0, -1, 0, -1};
};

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
            return settings.*flag ? Tr("on") : Tr("off");
          },
          [](Settings& settings, int) {
            settings.*flag = !(settings.*flag);
          }};
}

constexpr Option kOptions[] = {
    {Mark("Language"),
     [](const Settings& settings) {
       return LanguageName(settings.language);
     },
     [](Settings& settings, int step) {
       const auto count = std::ssize(kLanguages);
       const auto now = std::find(std::begin(kLanguages), std::end(kLanguages),
                                  settings.language) -
                        std::begin(kLanguages);
       settings.language = kLanguages[(now % count + step + count) % count];
       Speak(settings.language);
     }},
    Flag<&Settings::vim_mode>(Mark("Vim mode")),
    {Mark("Theme"),
     [](const Settings& settings) {
       return settings.theme == "light"  ? Tr("light")
              : settings.theme == "dark" ? Tr("dark")
                                         : Tr("system");
     },
     [](Settings& settings, int step) {
       // A terminal does not tell what the system has: that is dark here.
       const auto count = std::ssize(kThemeNames);
       const auto now = std::find(std::begin(kThemeNames),
                                  std::end(kThemeNames), settings.theme) -
                        std::begin(kThemeNames);
       settings.theme = kThemeNames[(now + step + count) % count];
       ResolveTheme(settings, /*system_light=*/false);
     }},
    {Mark("Accent colour"),
     [](const Settings& settings) {
       return Tr(settings.accent);
     },
     [](Settings& settings, int step) {
       const auto count = std::ssize(kAccentNames);
       const auto now = std::find(std::begin(kAccentNames),
                                  std::end(kAccentNames), settings.accent) -
                        std::begin(kAccentNames);
       settings.accent = kAccentNames[(now % count + step + count) % count];
     }},
    Flag<&Settings::live_preview>(Mark("Live preview")),
    Flag<&Settings::line_numbers>(Mark("Line numbers")),
    Flag<&Settings::word_wrap>(Mark("Word wrap")),
    {Mark("Tab width"),
     [](const Settings& settings) {
       return std::to_string(settings.tab_width);
     },
     [](Settings& settings, int step) {
       const int width =
           step > 0 ? settings.tab_width * 2 : settings.tab_width / 2;
       settings.tab_width = width > 8 ? 2 : width < 2 ? 8 : width;
     }},
    {Mark("Autosave delay (ms)"),
     [](const Settings& settings) {
       return std::to_string(settings.autosave_ms);
     },
     [](Settings& settings, int step) {
       settings.autosave_ms =
           std::clamp(settings.autosave_ms + 100 * step, 200, 10000);
     }},
    Flag<&Settings::sidebar_visible>(Mark("List beside the editor")),
    Flag<&Settings::mouse>(Mark("Mouse")),
    Flag<&Settings::auto_sync>(Mark("Automatic sync")),
    Flag<&Settings::reminders>(Mark("Remind of tasks")),
    Flag<&Settings::start_home>(Mark("Open on Home")),
};
// After those, how long the trash keeps things, which is not of the settings,
// and a row that opens the setup.
constexpr std::size_t kTrashRow = std::size(kOptions);
constexpr std::size_t kSetupRow = kTrashRow + 1;
// Less than this has no room for the lists beside the tasks.
constexpr int kTaskListsWidth = 60;

// A menu and what is in it; null stands for a line.
struct Menu {
  std::string name;
  std::vector<const CommandInfo*> rows;
};

std::vector<Menu> BuildMenus() {
  std::vector<Menu> menus;
  ForEachMenu(
      App::kTerminal,
      [&](std::string_view name) {
        menus.push_back({Tr(name), {}});
        // It marks the letter that opens the menu of a window.
        std::erase(menus.back().name, '&');
      },
      [&](const CommandInfo* command) {
        menus.back().rows.push_back(command);
      });
  for (auto& menu : menus) {
    // Without its lines rather than cut, in a window of 24 rows.
    if (menu.rows.size() > 20) std::erase(menu.rows, nullptr);
  }
  return menus;
}

// The choices of a new folder.
struct Choice {
  const char* title;
  const char* about;
};
constexpr Choice kWelcome[] = {
    {Mark("Start Here"), Mark("They stay here and go nowhere else")},
    {Mark("Connect My Devices..."), Mark("The same notes on all of them")},
    {Mark("Open a Folder..."), Mark("I already have notes")}};

// Gives everything the colours of the theme, where nothing else was chosen.
class Canvas : public ftxui::Node {
 public:
  // The shade is an area to tell apart; it may be empty.
  Canvas(Element child, const ftxui::Box& shade)
      : Node({std::move(child)}), shade_(shade) {}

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
        if (shade_.Contain(x, y)) {
          pixel.background_color = Colours().selection;
          if (UsedPalette() != Palette::kTheme) pixel.inverted = true;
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

 private:
  ftxui::Box shade_;
};

// Puts the cursor on a row chosen while drawing, after everything is drawn.
// What Placed builds never reaches the cursor FTXUI keeps in its
// requirements, so the place is remembered in a box instead.
class WithCursor : public ftxui::Node {
 public:
  WithCursor(Element child, const ftxui::Box* spot)
      : Node({std::move(child)}), spot_(spot) {}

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
    if (spot_->y_min >= 0 && spot_->y_min <= spot_->y_max &&
        spot_->x_min <= spot_->x_max) {
      screen.SetCursor({spot_->x_min, spot_->y_min,
                        ftxui::Screen::Cursor::Shape::BlockBlinking});
    }
  }

 private:
  const ftxui::Box* spot_;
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
    // As FTXUI does for the whole screen: some elements settle in steps.
    Status status;
    content->Check(&status);
    while (status.need_iteration && status.iteration < 20) {
      content->ComputeRequirement();
      content->SetBox(box_);
      status.need_iteration = false;
      ++status.iteration;
      content->Check(&status);
    }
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
        visits_(workspace.Root()),
        blank_(NewTab()),
        root_(std::make_unique<Pane>()),
        pane_(root_.get()),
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
    with_ = ftxui::Input(&replacement_, line);
    palette_ = ftxui::Input(&wanted_, line);
    when_ = ftxui::Input(&when_text_, line);
    hour_ = ftxui::Input(&hour_text_, line);
    // FTXUI shows no cursor in an empty field, so this takes its place.
    empty_ = ftxui::Renderer([] {
      auto cursor = ftxui::text(" ") | ftxui::focusCursorBarBlinking;
      return ftxui::vbox({ftxui::hbox({cursor, ftxui::filler()})});
    });
    // Direct children, as FTXUI shows the cursor only in a component that is
    // the active child of every one above it.
    for (const ftxui::Component& part :
         {search_, name_, find_, with_, palette_, when_, hour_, empty_}) {
      Add(part);
    }
    Guard([this] {
      Restore();
      Reload();
      WaitForMidnight();
      if (host_.home && settings_.start_home) Home();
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
    if (mode_ == Mode::kFind) {
      return (writing_ ? replacement_ : needle_).empty() ? empty_ : Finding();
    }
    if (mode_ == Mode::kPalette || mode_ == Mode::kFiles ||
        mode_ == Mode::kLists || mode_ == Mode::kOrders ||
        mode_ == Mode::kFolders) {
      return wanted_.empty() ? empty_ : palette_;
    }
    if (mode_ == Mode::kSetup) return panel_;
    if (mode_ == Mode::kDevices) return devices_;
    if (mode_ == Mode::kTable) return table_;
    if (mode_ == Mode::kBoard) return task_;
    if (mode_ == Mode::kDate) {
      using Part = DatePicker::Part;
      if (picker_->Where() == Part::kList) {
        return when_text_.empty() ? empty_ : when_;
      }
      if (picker_->Where() == Part::kTime) {
        return hour_text_.empty() ? empty_ : hour_;
      }
    }
    return nullptr;
  }

  bool Focusable() const override { return true; }

  Element OnRender() override {
    FollowServer();
    tab_->editor->SetEditing(Editing());
    cursor_box_ = {0, 0, -1, -1};
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Element top = text(" " + Tr("Notes")) | bold;
    if (mode_ == Mode::kSearch || !query_.empty()) {
      auto search = mode_ == Mode::kSearch ? Field(search_) : search_->Render();
      top = hbox({text(" / ") | color(Colours().accent), search | flex});
      if (Searching() && !entries_.empty()) {
        top = hbox(
            {std::move(top) | flex, text(" " + Notes(entries_.size()) + " ") |
                                        color(Colours().muted)});
      }
    }
    const bool tasks = BoardShown();
    if (tasks) top = text(" " + Tr("Tasks")) | bold;
    auto sidebar =
        vbox({top, separator(),
              std::make_shared<Placed>([this, tasks](const Box& box) {
                return tasks ? EntriesView(box) : ListView(box);
              })}) |
        size(WIDTH, EQUAL, tasks ? 24 : 30);
    // The home has no list, and in a narrow window tasks matter more.
    bool listed = tasks ? !HomeShown() && settings_.sidebar_visible &&
                              Terminal::Size().dimx >= kTaskListsWidth
                        : settings_.sidebar_visible || !AtText();
    if (!listed || tasks) list_box_ = {0, -1, 0, -1};
    if (!listed || !tasks) entries_box_ = {0, -1, 0, -1};
    std::string open = tab_->session.Id();
    Undraw(*root_);
    Element main = std::make_shared<Placed>([this](const Box& box) {
      return BoardShown() ? BoardBody(box) : PaneView(*root_, box);
    });

    const bool failed = !status_.empty() && status_ == failure_;
    Element prompt = text(" " + Printable(status_)) |
                     color(failed ? Colours().warning : Colours().accent);
    Element hints;
    std::string keys;
    const auto fits = [&keys] {
      // Between a frame, and after a blank.
      return string_width(keys) + 3 <= Terminal::Size().dimx;
    };
    // Shorter in a narrow window, as programs for terminals write them: all
    // of them, as two ways of writing the same would look like two keys.
    const auto shorten = [&] {
      if (fits()) return;
      for (auto at = keys.find("Ctrl+"); at != std::string::npos;
           at = keys.find("Ctrl+", at)) {
        keys.replace(at, 5, "^");
      }
    };
    const auto list_keys = [&](const std::string& about_note) {
      keys = about_note + "  " + Tr("l links  Ctrl+P open  > commands  q quit");
      if (host_.status && !host_.status().empty()) {
        keys += "  " + (Connected() ? Tr("s sync") : Tr("s connect"));
      }
      shorten();
    };
    list_keys(preview_ ? Tr("p source  PgUp/PgDn scroll  z diagrams")
                       : Tr("p preview"));
    if (preview_ && !fits()) list_keys(Tr("p source  z diagrams"));
    // Two rows, unless there is something to say.
    if (mode_ == Mode::kList && status_.empty()) {
      prompt = text(chosen_.folder
                        ? " " + Tr("⏎ ←→ fold  n new note here  f new folder  "
                                   "r rename or move  d trash  / search")
                        : " " + Tr("⏎ edit  n new  f folder  r rename or move  "
                                   "c copy  d trash  / search")) |
               color(Colours().muted);
    }
    if (const auto marked = Marked().size();
        mode_ == Mode::kList && marked > 0 && status_.empty()) {
      prompt = text(" " + Tr("{0} selected", marked)) | bold;
      keys = Tr("Space mark  M move to folder  d trash  Esc unmark");
    }
    if (mode_ == Mode::kList && offers_setup_ && status_.empty()) {
      prompt =
          text(" " + Tr("Or just press n and write.")) | color(Colours().muted);
      keys = Tr("↑↓ select  ⏎ accept  n new note  q quit");
    }
    if (mode_ == Mode::kEditor) {
      const bool typing = tab_->editor->Typing();
      const bool plain = !settings_.vim_mode && !tab_->session.ReadOnly();
      const std::string first = typing  ? Tr("Esc stop editing")
                                : plain ? Tr("i edit  Esc back")
                                        : Tr("Esc back");
      // The preview is where diagrams are seen, so it goes before the rest.
      const std::string preview = "  " + Tr("Alt+V preview");
      const std::string rest =
          "  " + Tr("Ctrl+P open  Ctrl+F find  Ctrl+T format") + "  " +
          (root_->tabs.empty() ? Tr("F6 pane") : Tr("F12 link")) + "  " +
          Tr("Ctrl+Q quit");
      keys = first + preview + rest;
      shorten();
      if (!fits()) {
        keys = first + rest;
        shorten();
      }
      if (!tab_->editor->VimPrompt().empty()) {
        prompt = hbox({text(" " + Printable(tab_->editor->VimPrompt())),
                       text(" ") | inverted});
      } else if (!tab_->editor->Message().empty()) {
        prompt = text(" " + Printable(tab_->editor->Message())) |
                 color(Colours().accent);
      }
    } else if (mode_ == Mode::kFind) {
      const auto field = [this](const ftxui::Component& one,
                                const std::string& typed) {
        return (one == Finding() ? Field(one) : text(Printable(typed))) | flex;
      };
      Elements row = {text(" " + Tr("Find:") + " ") | color(Colours().accent),
                      field(find_, needle_)};
      if (replacing_) {
        row.push_back(text(" " + Tr("Replace with:") + " ") |
                      color(Colours().accent));
        row.push_back(field(with_, replacement_));
      }
      row.push_back(text(status_));
      prompt = hbox(std::move(row));
      keys = !replacing_ ? Tr("⏎ next  ↑↓ previous, next  Esc back to the note")
             : writing_
                 ? Tr("⏎ replace  Alt+A all  ↑↓ matches  Tab field  Esc back")
                 : Tr("⏎ next  Alt+A replace all  ↑↓ matches  Tab field  Esc "
                      "back");
    } else if (mode_ == Mode::kFormat) {
      // Two rows, so that all of it fits in 80 columns.
      Elements rows[2];
      for (const auto& choice : kFormats) {
        // As wide as each other, with the two below in the second one.
        auto& row =
            rows[&choice - kFormats <= std::ssize(kFormats) / 2 ? 0 : 1];
        row.push_back(hbox({text(" " + std::string(1, choice.key)) | bold |
                                color(Colours().accent),
                            text(" " + Tr(WordOf(choice.id)) + " ")}) |
                      reflect(format_boxes_[&choice - kFormats]));
      }
      rows[1].push_back(hbox({text(" x") | bold | color(Colours().accent),
                              text(" " + Tr(WordOf(CommandId::kToggleTask)))}) |
                        reflect(format_boxes_[std::size(kFormats)]));
      rows[1].push_back(hbox({text(" t") | bold | color(Colours().accent),
                              text(" " + Tr(WordOf(CommandId::kTable)))}) |
                        reflect(format_boxes_[std::size(kFormats) + 1]));
      prompt = hbox(std::move(rows[0]));
      hints = hbox(std::move(rows[1]));
    } else if (mode_ == Mode::kLinks) {
      keys = Tr("↑↓ select  ⏎ open  Esc back");
    } else if (mode_ == Mode::kPalette) {
      keys =
          Tr("type to find a note  > commands  ↑↓ select  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kLists) {
      keys = Tr("type to find a list or name a new one  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kFolders) {
      keys = Tr("type to find a folder or name a new one  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kOrders) {
      keys = Tr("↑↓ select  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kFiles) {
      keys = Tr("type to filter  ↑↓ select  ⏎ open or insert  ⌫ up  Esc close");
    } else if (mode_ == Mode::kSettings) {
      keys = Tr("↑↓ select  ←→ ⏎ change  Esc close");
    } else if (mode_ == Mode::kMenu) {
      keys = Tr("←→ menu  ↑↓ select  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kDate) {
      keys = Tr("↑↓ select  Tab calendar and time  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kBoard) {
      if (Welcomes()) {
        keys = Tr("↑↓ select  ⏎ accept  a add a task  n new note  Esc notes");
      } else if (HomeShown()) {
        keys =
            Tr("⏎ open  Space tick  a add a task  n new note  Esc notes  "
               "Ctrl+G tasks");
      } else {
        if (status_.empty() && !task_) {
          prompt = text(" " + Tr("⏎ open  Space tick  Ctrl+E date  a add  "
                                 "m move  u undo")) |
                   color(Colours().muted);
        }
        const auto& scope = board_.Scope();
        keys = Tr("←→ lists  f new list");
        if (scope.id != kInbox && IsTaskList(scope.id)) {
          keys += "  " + Tr("r rename  d trash");
        }
        if (!scope.id.empty()) keys += "  " + Tr("o as a note");
        keys += "  " + Tr("Esc notes");
      }
      if (task_) keys = task_->Keys();
    } else if (mode_ == Mode::kTrash) {
      prompt = trash_->Prompt();
      keys = trash_->Keys();
    } else if (mode_ == Mode::kDevices) {
      keys = devices_->Keys();
    } else if (mode_ == Mode::kTable) {
      keys = table_->Keys();
    } else if (mode_ == Mode::kSetup) {
      keys = Tr("Tab ↑↓ move  ⏎ accept  Esc close");
    } else if (mode_ == Mode::kTrouble) {
      keys =
          Printable(trouble_.button) + ": ⏎  " + Tr("any other key goes back");
    } else if (mode_ == Mode::kAbout) {
      keys = Tr("any key goes back");
    } else if (mode_ == Mode::kDiagram) {
      prompt = text(" " +
                    (figures_[diagram_].table
                         ? Tr("Table {0} of {1}", diagram_ + 1, figures_.size())
                         : Tr("Diagram {0} of {1}", diagram_ + 1,
                              figures_.size()))) |
               color(Colours().muted);
      keys = figures_.size() > 1 ? Tr("←↑↓→ move  Tab next one  Esc back")
                                 : Tr("←↑↓→ move  Esc back");
    } else if (mode_ == Mode::kSearch) {
      keys = Tr("type to search  ↑↓ select  ⏎ open  Esc folders");
    } else if (mode_ == Mode::kName) {
      const bool rename = naming_ == Naming::kRename;
      const bool exports = naming_ == Naming::kExport;
      const bool task = naming_ == Naming::kTask;
      const bool list =
          naming_ == Naming::kList || (rename && back_ == Mode::kBoard);
      const auto label =
          rename                        ? " " + Tr("New name:") + " "
          : naming_ == Naming::kCommand ? std::string(" :")
          : exports
              ? " " +
                    Tr("Export for {0} to:", Tr(pdf::NameOf(profile_).title)) +
                    " "
          : task                         ? " " + Tr("New task:") + " "
          : list                         ? " " + Tr("New list:") + " "
          : naming_ == Naming::kFolder   ? " " + Tr("New folder:") + " "
          : naming_ == Naming::kSaveCopy ? " " + Tr("Save a copy to:") + " "
          : naming_ == Naming::kBringBack
              ? " " + Tr("Copy to bring back:") + " "
          : naming_ == Naming::kOpen ? " " + Tr("Folder of notes:") + " "
                                     : " " + Tr("New note:") + " ";
      prompt = hbox({text(label) | color(Colours().accent), Field(name_) | flex,
                     text(Printable(status_))});
      keys = naming_ == Naming::kCommand
                 ? Tr("⏎ run  e name  vs split  preview  qa quit  Esc cancel")
             : exports ? Tr("⏎ export  Esc cancel")
             : naming_ == Naming::kOpen || naming_ == Naming::kSaveCopy ||
                     naming_ == Naming::kBringBack
                 ? Tr("⏎ accept  Esc cancel")
             : task   ? Tr("⏎ add  friday 9pm is a date  Esc cancel")
             : list   ? Tr("⏎ accept  Esc cancel")
             : rename ? Tr("⏎ rename  / moves to a folder  Esc cancel")
                      : Tr("⏎ create  / puts it in a folder  Esc cancel");
    } else if (mode_ == Mode::kDelete) {
      prompt =
          text(" " +
               (keeping_ ? Tr("Keep this version of {0}, and move the others "
                              "to the trash?",
                              Printable(SharedName(target_.path)))
                : target_.folder
                    ? Tr("Move \"{0}\" with {1} to trash?",
                         Printable(target_.path), Notes(target_notes_))
                    : Tr("Move \"{0}\" to trash?", Printable(target_.path))) +
               " " + Tr("(y/N)")) |
          bold;
      keys = Tr("y confirm  any other key cancels");
    }
    if (ShowsNotice()) {
      prompt = text(" " + Printable(notice_)) | color(Colours().warning) | bold;
      if (!taken_.empty() && mode_ == Mode::kList) {
        keys = Tr("u restore  Esc dismiss");
      }
    }
    if (!unsaved_.empty()) {
      prompt = text(" " + (quit_armed_ ? Tr("Not saved. Ctrl+Q again discards "
                                            "your edits")
                                       : Printable(unsaved_))) |
               color(Colours().warning) | bold;
    }
    shorten();
    if (!hints) hints = text(" " + keys) | color(Colours().muted);
    if (mode_ == Mode::kTrash) {
      open = Tr("Trash");
      listed = false;
      main = trash_->Draw(screen_box_.x_max - screen_box_.x_min - 1);
    }
    auto screen =
        vbox({mode_ == Mode::kMenu
                  ? MenuNames()
                  : Heading(BoardShown() ? board_.Title() : open),
              separator(),
              (listed ? hbox({sidebar | bgcolor(Colours().sidebar), separator(),
                              main | flex})
                      : std::move(main)) |
                  flex,
              separator(), hbox({prompt | flex, StateView()}), hints}) |
        border;
    if (mode_ == Mode::kPalette || mode_ == Mode::kLists ||
        mode_ == Mode::kOrders || mode_ == Mode::kFolders) {
      screen = dbox({std::move(screen), PaletteView()});
    } else if (mode_ == Mode::kSettings) {
      screen = dbox({std::move(screen), SettingsView()});
    } else if (mode_ == Mode::kMenu) {
      screen = dbox({std::move(screen), MenuView()});
    } else if (mode_ == Mode::kFiles) {
      screen = dbox({std::move(screen), FilesView()});
    } else if (mode_ == Mode::kDate) {
      screen = dbox({std::move(screen), DateView()});
    } else if (mode_ == Mode::kSetup) {
      // Not Placed, which would hide the cursor of its fields.
      const int columns = screen_box_.x_max - screen_box_.x_min + 1;
      screen = dbox(
          {std::move(screen),
           panel_->Draw(columns, screen_box_.y_max - screen_box_.y_min + 1)});
    } else if (mode_ == Mode::kDevices) {
      screen =
          dbox({std::move(screen),
                devices_->Draw(screen_box_.x_max - screen_box_.x_min + 1,
                               screen_box_.y_max - screen_box_.y_min + 1)});
    }
    if (mode_ == Mode::kTable) {
      screen = dbox({std::move(screen),
                     table_->Draw(screen_box_.x_max - screen_box_.x_min + 1,
                                  screen_box_.y_max - screen_box_.y_min + 1)});
    }
    auto canvas =
        std::make_shared<Canvas>(std::move(screen) | reflect(screen_box_),
                                 landing_ ? landing_->box : Box{0, -1, 0, -1});
    // What is open over a list, and what is typed below it, have their own.
    if (mode_ != Mode::kList && mode_ != Mode::kLinks &&
        (mode_ != Mode::kBoard || task_)) {
      return canvas;
    }
    return std::make_shared<WithCursor>(std::move(canvas), &cursor_box_);
  }

  bool OnEvent(Event event) override {
    if (event.is_mouse()) {
      Guard([&] {
        HandleMouse(event.mouse());
      });
      visits_.Show(tab_->session.Id());
      return true;
    }
    // tmux and others have their own codes for these, which FTXUI passes on.
    const std::string& code = event.input();
    if (code == "\x1b[1~" || code == "\x1b[7~" || code == "\x1bOH") {
      event = Event::Home;
    } else if (code == "\x1b[4~" || code == "\x1b[8~" || code == "\x1bOF") {
      event = Event::End;
    }
    // Only the next key takes back a note that a link made.
    if (event != Event::CtrlZ && event != Event::Character('u') &&
        event != Event::Custom && event != AutosaveEvent()) {
      made_.clear();
      last_move_.reset();
      last_gone_.clear();
    }
    Guard([&] {
      Handle(std::move(event));
    });
    visits_.Show(tab_->session.Id());
    return true;
  }

 private:
  bool Editing() const {
    return mode_ == Mode::kEditor || mode_ == Mode::kFind ||
           mode_ == Mode::kFormat ||
           ((mode_ == Mode::kPalette || mode_ == Mode::kSettings ||
             mode_ == Mode::kFiles || mode_ == Mode::kSetup ||
             mode_ == Mode::kDevices || mode_ == Mode::kMenu ||
             mode_ == Mode::kDate) &&
            back_ == Mode::kEditor);
  }

  // Whether what is due takes the place of the notes, even below a question.
  bool BoardShown() const {
    return mode_ == Mode::kBoard ||
           ((mode_ == Mode::kPalette || mode_ == Mode::kSettings ||
             mode_ == Mode::kMenu || mode_ == Mode::kDate ||
             mode_ == Mode::kName || mode_ == Mode::kLists ||
             mode_ == Mode::kDelete) &&
            back_ == Mode::kBoard);
  }

  bool HomeShown() const {
    return BoardShown() && board_.Scope().kind == TaskScope::Kind::kHome;
  }

  // Whether the choices of a new folder are on screen.
  bool Welcomes() const {
    return offers_setup_ && (mode_ == Mode::kList || HomeShown());
  }

  // Where to go back to from what is about to be opened.
  Mode Here() const {
    return Editing()      ? Mode::kEditor
           : BoardShown() ? Mode::kBoard
                          : Mode::kList;
  }

  // Also while something is asked about the note being edited.
  bool AtText() const {
    return Editing() || ((mode_ == Mode::kName || mode_ == Mode::kDelete) &&
                         back_ == Mode::kEditor);
  }

  bool NoteOpen() {
    if (tab_->session.Id().empty()) status_ = Tr("No note is open");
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
      return text(!Searching() ? " " + Tr("No notes yet. Press n.")
                               : " " + Tr("No matching notes")) |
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
    const auto now = Now();
    const std::size_t last = std::min(rows_.size(), list_top_ + height);
    for (std::size_t i = list_top_; i < last; ++i) {
      const ListRow& entry = rows_[i];
      // The first place is for the mark.
      std::string label(
          static_cast<std::size_t>((IsMarked(entry) ? 0 : 1) + 2 * entry.depth),
          ' ');
      if (entry.folder) {
        const bool folded = collapsed_.contains(entry.path);
        label += folded ? "▸ " : "▾ ";
      }
      const int width = box.x_max - box.x_min + (IsMarked(entry) ? 0 : 1);
      std::string beside;
      if (entry.versions > 0) {
        beside = VersionsLabel(entry.versions) + ' ';
      } else if (entry.changed) {
        beside = AgeLabel(*entry.changed, now) + ' ';
        // The name matters more.
        if (string_width(label + entry.name) + string_width(beside) + 1 >
            width) {
          beside.clear();
        }
      }
      const int used = string_width(beside);
      const int indent = string_width(label);
      auto row = text(
          label +
          ShortenName({Printable(entry.name), {}}, width - used - indent).text);
      if (Searching()) {
        row = FoundRow(entry, label, beside, width);
      } else if (used > 0) {
        row =
            hbox({std::move(row), filler(),
                  text(beside) | color(entry.versions > 0 ? Colours().warning
                                                          : Colours().muted)});
      }
      if (IsMarked(entry)) {
        row = hbox({text("✓") | color(Colours().accent), std::move(row)});
      }
      if (i == selected_ && !BoardShown()) {
        // Quieter while the keys go to the note. The cursor is only the
        // list's own when the keys go to it, not beside the editor.
        row = Editing() ? row | bold | Quiet()
                        : row | bold | color(Colours().accent) | inverted;
        if (!Editing()) {
          row = row | reflect(cursor_box_);
        }
      } else if (!entry.folder && entry.path == tab_->session.Id()) {
        row = row | color(Colours().accent);
      }
      if (drop_ && i != selected_ &&
          (drop_->empty() || entry.path == *drop_ ||
           entry.path.starts_with(*drop_ + "/"))) {
        row = row | Underlaid();
      }
      shown.push_back(std::move(row));
    }
    return vbox(std::move(shown));
  }

  // A note found, with its folder beside it, or a line of it.
  static Element FoundRow(const ListRow& entry, const std::string& label,
                          const std::string& versions, int width) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Elements row{text(label)};
    const int room = width - string_width(label);
    if (entry.line > 0) {
      AddMarked(row, {entry.name, entry.marks}, room, Colours().muted);
      return hbox(std::move(row));
    }
    const int left =
        AddMarked(row, ShortenName({entry.name, entry.marks}, room), room,
                  Colours().text);
    const std::string beside =
        versions.empty() ? Printable(entry.inside) + ' ' : versions;
    row.push_back(filler());
    // The name matters more than the folder.
    if (left > 4) {
      row.push_back(
          text("  " + Shorten(beside, left - 2)) |
          color(versions.empty() ? Colours().muted : Colours().warning));
    }
    return hbox(std::move(row));
  }

  // Whether the list shows what was found instead of the folders.
  bool Searching() const {
    return query_.find_first_not_of(' ') != std::string::npos;
  }

  bool Chosen(const ListRow& row) const {
    return row.path == chosen_.path && row.folder == chosen_.folder &&
           row.line == chosen_.line;
  }

  // Works out the rows, keeping the selection where it was if it still exists.
  void Arrange() {
    KeepFoldedFolders(workspace_.Root(), collapsed_);
    rows_.clear();
    if (Searching()) {
      rows_ = found_;
    } else {
      for (auto& row : BuildTree(entries_, collapsed_, dates_)) {
        rows_.push_back({std::move(row)});
      }
    }
    // Nothing is moved without being seen.
    std::erase_if(marked_, [this](const std::string& id) {
      return std::none_of(rows_.begin(), rows_.end(), [&id](const auto& row) {
        return !row.folder && row.path == id;
      });
    });
    if (Editing() && (chosen_.folder || chosen_.path != tab_->session.Id())) {
      chosen_ = {tab_->session.Id(), false};
    }
    auto found = Find();
    if (found == rows_.end() && std::exchange(chosen_.line, 0) > 0) {
      found = Find();
    }
    if (found == rows_.end() && !Searching()) {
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
    if (found == rows_.end() && !chosen_.folder && IsTaskList(chosen_.path) &&
        workspace_.Read(chosen_.path)) {
      // It is open, and in no row.
      selected_ = rows_.size();
      return;
    }
    if (found == rows_.end() && !rows_.empty()) {
      const auto is_note = [](const ListRow& row) {
        return !row.folder && row.line == 0;
      };
      const auto near = rows_.begin() + static_cast<std::ptrdiff_t>(
                                            std::min(selected_, rows_.size()));
      found = std::find_if(near, rows_.end(), is_note);
      if (found == rows_.end()) {
        const auto before = std::find_if(std::make_reverse_iterator(near),
                                         rows_.rend(), is_note);
        found = before == rows_.rend() ? rows_.begin() : before.base() - 1;
      }
      chosen_ = {found->path, found->folder};
      // While typing a search nothing opens by itself.
      strayed_ = mode_ != Mode::kSearch;
    }
    selected_ = static_cast<std::size_t>(found - rows_.begin());
  }

  // What the keys of the list act on, in its order; none without marks.
  std::vector<std::string> Marked() const {
    std::vector<std::string> marked;
    if (Editing() || BoardShown()) return marked;
    for (const auto& row : rows_) {
      if (IsMarked(row)) marked.push_back(row.path);
    }
    return marked;
  }

  bool IsMarked(const ListRow& row) const {
    return !row.folder && row.line == 0 && marked_.contains(row.path);
  }

  void MarkNote() {
    if (rows_.empty()) return;
    if (chosen_.folder) {
      status_ = Tr("Only notes can be marked");
      return;
    }
    if (marked_.erase(chosen_.path) == 0) marked_.insert(chosen_.path);
    // Past the lines found in it.
    std::size_t next = selected_ + 1;
    while (next < rows_.size() && rows_[next].line > 0) ++next;
    Move(static_cast<int>(next - selected_));
  }

  std::vector<ListRow>::iterator Find() {
    return std::find_if(rows_.begin(), rows_.end(), [this](const auto& row) {
      return Chosen(row);
    });
  }

  void CollapseAll() {
    query_.clear();
    Relist();
    collapsed_ = AllFolders(entries_);
    FocusList();
    Arrange();
  }

  // Asks in which order the list is.
  void SortNotes() {
    FocusList();
    back_ = mode_;
    mode_ = Mode::kOrders;
    status_.clear();
    wanted_.clear();
    line_cursor_ = 0;
    FillPalette();
    offered_ = static_cast<std::size_t>(NoteOrderOf(settings_.sort).order);
  }

  void FillOrders() {
    offers_.clear();
    offered_ = 0;
    std::vector<std::string> titles;
    for (const auto& each : kNoteOrders) titles.push_back(Tr(each.title));
    for (const auto& title : FuzzyFilter(titles, wanted_)) {
      const auto at = static_cast<std::size_t>(
          std::find(titles.begin(), titles.end(), title) - titles.begin());
      const auto& each = kNoteOrders[at];
      offers_.push_back({Offer::Kind::kList, each.key, title,
                         settings_.sort == each.key ? "✓" : ""});
    }
  }

  void SortBy(const NoteOrderChoice& chosen) {
    mode_ = back_;
    // As the list shows it now, before it follows the selection again.
    const bool in_sight =
        selected_ >= list_top_ &&
        selected_ < list_top_ + static_cast<std::size_t>(std::max(
                                    list_box_.y_max - list_box_.y_min + 1, 1));
    settings_.sort = chosen.key;
    SaveSettings(workspace_.Root(), settings_);
    Relist();
    list_follow_ = in_sight;
    if (!in_sight) list_top_ = 0;
    status_ = Tr("Sorted: {0}", Tr(chosen.title));
  }

  void Fold(const std::string& folder) {
    if (Searching()) return;
    if (!collapsed_.erase(folder)) collapsed_.insert(folder);
    if (!Editing()) chosen_ = {folder, true};
    list_follow_ = true;
    Arrange();
  }

  // Left folds, or goes to the folder around; right unfolds, or goes inside.
  void Turn(bool inwards) {
    if (rows_.empty() || Searching()) return;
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
    if (mode_ == Mode::kPalette || mode_ == Mode::kFiles ||
        mode_ == Mode::kLists || mode_ == Mode::kOrders ||
        mode_ == Mode::kFolders) {
      return PointPalette(mouse);
    }
    if (mode_ == Mode::kSettings) return PointSettings(mouse);
    if (mode_ == Mode::kMenu) return PointMenu(mouse);
    if (mode_ == Mode::kDate) return PointDate(mouse);
    if (mode_ == Mode::kSetup) {
      panel_->Point(mouse);
      return ClosePanel();
    }
    if (mode_ == Mode::kTrash) return trash_->Point(mouse);
    if (mode_ == Mode::kDevices) {
      devices_->Point(mouse);
      return CloseDevices();
    }
    if (mode_ == Mode::kTable) {
      table_->Point(mouse);
      return CloseTable();
    }
    if (mode_ == Mode::kBoard && entries_box_.Contain(mouse.x, mouse.y) &&
        (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown)) {
      return StepEntry(mouse.button == Mouse::WheelUp ? -1 : 1);
    }
    if (Welcomes() && (mode_ == Mode::kList || mode_ == Mode::kBoard) &&
        mouse.button == Mouse::Left && mouse.motion == Mouse::Pressed) {
      for (std::size_t i = 0; i < std::size(kWelcome); ++i) {
        if (welcome_boxes_[i].Contain(mouse.x, mouse.y)) return Welcome(i);
      }
    }
    if (mode_ == Mode::kBoard && board_box_.Contain(mouse.x, mouse.y)) {
      return PointBoard(mouse);
    }
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return Wheel(mouse.x, mouse.y,
                   mouse.button == Mouse::WheelDown ? kWheelRows : -kWheelRows);
    }
    if (mouse.motion == Mouse::Released) {
      sizing_ = nullptr;
      tab_->editor->Release();
      if (std::exchange(dragging_, false) && mode_ == Mode::kEditor) {
        if (const auto cell = tab_->editor->ClickedCell()) {
          return EditTable(*cell);
        }
      }
      return Drop();
    }
    if (mouse.button == Mouse::Middle && mouse.motion == Mouse::Pressed) {
      if (auto* tab = TabAt(mouse.x, mouse.y).second) CloseTab(*tab);
      return;
    }
    if (mouse.button != Mouse::Left) return;
    if (mouse.motion == Mouse::Moved) {
      if (dragging_ && mode_ == Mode::kEditor)
        tab_->editor->Drag(mouse.x, mouse.y);
      if (sizing_ != nullptr) Resize(mouse.x, mouse.y);
      if (grabbed_) DragItem(mouse.x, mouse.y);
      return;
    }
    const bool twice = Twice(mouse);
    quit_armed_ = false;
    grabbed_.reset();
    if (mode_ == Mode::kAbout) mode_ = Mode::kList;
    if (state_box_.Contain(mouse.x, mouse.y)) return SyncNow();
    if (mode_ == Mode::kTrouble) mode_ = back_;
    if (mode_ == Mode::kFormat) {
      for (std::size_t i = 0; i < std::size(format_boxes_); ++i) {
        if (format_boxes_[i].Contain(mouse.x, mouse.y)) {
          return PickFormat(i < std::size(kFormats)    ? kFormats[i].key
                            : i == std::size(kFormats) ? 'x'
                                                       : 't');
        }
      }
    }
    if (menu_word_.Contain(mouse.x, mouse.y)) return OpenMenu();
    for (std::size_t i = 0; i < std::size(places_); ++i) {
      if (places_[i].Contain(mouse.x, mouse.y)) return GoTo(i);
    }
    if (entries_box_.Contain(mouse.x, mouse.y)) return ClickEntry(mouse);
    if (list_box_.Contain(mouse.x, mouse.y)) return ClickList(mouse, twice);
    if (mode_ == Mode::kBoard) return;
    if (const auto [pane, tab] = TabAt(mouse.x, mouse.y); tab != nullptr) {
      if (tab == pane->shown && mouse.x == pane->close_x) {
        return CloseTab(*tab);
      }
      if (tab == tab_ && twice) tab->kept = true;
      SwitchTo(*tab);
      if (tab_ == tab) Grab({tab->session.Id(), false}, mouse, twice, true);
      return;
    }
    if (auto* split = BarAt(*root_, mouse.x, mouse.y)) {
      if (twice) {
        split->share = 500;
      } else {
        sizing_ = split;
      }
      return;
    }
    auto* pane = PaneAt(mouse.x, mouse.y);
    if (pane != nullptr && pane != pane_) {
      SwitchTo(*pane->shown);
      if (pane != pane_) return;
    }
    if (tab_->session.Id().empty()) return;
    if (mode_ == Mode::kLinks) return ClickLinks(mouse.x, mouse.y);
    if (mode_ == Mode::kDiagram) return;
    if (Reading(*tab_) || tab_->view_box.Contain(mouse.x, mouse.y)) {
      return ClickPreview(mouse.x, mouse.y);
    }
    ClickNote(mouse, twice);
  }

  void Wheel(int x, int y, int rows) {
    if (list_box_.Contain(x, y)) {
      list_follow_ = false;
      const auto step = static_cast<std::size_t>(std::abs(rows));
      // Drawing limits it to the last page.
      list_top_ =
          rows > 0 ? list_top_ + step : list_top_ - std::min(step, list_top_);
      return;
    }
    // What is under the pointer scrolls, focused or not.
    auto* pane = PaneAt(x, y);
    if (pane == nullptr || pane->shown == nullptr) return;
    Tab& tab = *pane->shown;
    if (&tab == tab_ && mode_ == Mode::kLinks) {
      HandleLinks(rows > 0 ? Event::ArrowDown : Event::ArrowUp);
    } else if (&tab == tab_ && mode_ == Mode::kDiagram) {
      diagram_y_ += rows;
    } else if (Reading(tab)) {
      ScrollPreview(tab, rows);
    } else if (tab.editor->Contains(x, y) || tab.view_box.Contain(x, y)) {
      tab.editor->ScrollRows(rows);
    }
  }

  void Resize(int x, int y) {
    Pane& split = *sizing_;
    const bool columns = split.kind == PaneLayout::Kind::kColumns;
    const int from = columns ? split.box.x_min : split.box.y_min;
    const int length = (columns ? split.box.x_max : split.box.y_max) - from;
    if (length < 1) return;
    split.share =
        std::clamp(((columns ? x : y) - from) * 1000 / length, 50, 950);
  }

  // Starts what may become a drag, or turn out to be a click.
  void Grab(const Item& item, const ftxui::Mouse& mouse, bool twice, bool tab) {
    grabbed_ = item;
    grabbed_x_ = mouse.x;
    grabbed_y_ = mouse.y;
    grabbed_twice_ = twice;
    grabbed_tab_ = tab;
    moved_ = false;
  }

  void ClickList(const ftxui::Mouse& mouse, bool twice) {
    const auto row =
        list_top_ + static_cast<std::size_t>(mouse.y - list_box_.y_min);
    if (row >= rows_.size()) return;
    // First, as saving may change the rows.
    const Item item{rows_[row].path, rows_[row].folder, rows_[row].line};
    if (!Save()) return;
    // Notes open and folders fold once the button is up, unless dragged.
    Grab(item, mouse, twice, false);
    if (!grabbed_->folder || Editing()) return;
    mode_ = Mode::kList;
    status_.clear();
    chosen_ = *grabbed_;
    selected_ = row;
  }

  void ClickItem(const Item& item, bool twice) {
    if (item.folder) return Fold(item.path);
    if (!Save()) return;
    // Keys keep their meaning, so that typing is not taken for commands.
    const bool edit = Editing() || twice;
    mode_ = Mode::kList;
    status_.clear();
    chosen_ = item;
    if (Searching()) {
      Arrange();
      if (selected_ < rows_.size() && rows_[selected_].at) return OpenFound();
    }
    if (item.path != tab_->session.Id()) Open(item.path);
    if (twice) tab_->kept = true;
    Arrange();
    if (edit) Edit();
  }

  // The folder that would receive what is dragged, if that changes anything.
  std::optional<std::string> DropFolder(int x, int y) const {
    if (!list_box_.Contain(x, y) || grabbed_tab_ || Searching()) {
      return std::nullopt;
    }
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
    // The hand may shake a little along a row of the list.
    if (y != grabbed_y_ || (grabbed_tab_ && x != grabbed_x_) ||
        !(grabbed_tab_ || list_box_.Contain(x, y))) {
      moved_ = true;
    }
    if (!moved_) return;
    landing_ = grabbed_->folder ? std::nullopt : FindLanding(x, y);
    drop_ = DropFolder(x, y);
    status_ = "";
    if (drop_) {
      status_ = Tr("Move {0} to {1}", grabbed_->path,
                   drop_->empty() ? Tr("the top") : *drop_ + "/");
    }
  }

  // Where among the panes a note would go, if that changes anything.
  std::optional<Landing> FindLanding(int x, int y) {
    auto* pane = PaneAt(x, y);
    if (pane == nullptr) return std::nullopt;
    const ftxui::Box& box = pane->box;
    const auto here = static_cast<std::size_t>(
        std::find_if(pane->tabs.begin(), pane->tabs.end(),
                     [this](const auto& tab) {
                       return tab->session.Id() == grabbed_->path;
                     }) -
        pane->tabs.begin());
    const std::size_t count = pane->tabs.size();
    const bool inside = here < count;
    Landing landing{pane, DropZone::kCenter, count, box};
    if (y == box.y_min) {
      landing.box.y_max = y;
      const auto& boxes = pane->tab_boxes;
      for (std::size_t i = 0; i < boxes.size(); ++i) {
        if (!boxes[i].Contain(x, y)) continue;
        landing.index = pane->first_tab + i;
        landing.box = boxes[i];
        // Towards the right it goes after the tab under the pointer.
        if (inside && landing.index > here) ++landing.index;
      }
      if (inside && (landing.index == here || landing.index == here + 1)) {
        return std::nullopt;
      }
      return landing;
    }
    const int width = box.x_max - box.x_min + 1;
    const int height = box.y_max - box.y_min + 1;
    landing.zone = ZoneAt(x - box.x_min, y - box.y_min, width, height);
    if (landing.zone == DropZone::kCenter) {
      if (inside) return std::nullopt;
      return landing;
    }
    if (count == (inside ? 1U : 0U) || !CanSplit(*pane, landing.zone)) {
      return std::nullopt;
    }
    if (landing.zone == DropZone::kLeft) landing.box.x_max -= width / 2;
    if (landing.zone == DropZone::kRight) landing.box.x_min += width / 2;
    if (landing.zone == DropZone::kTop) landing.box.y_max -= height / 2;
    if (landing.zone == DropZone::kBottom) landing.box.y_min += height / 2;
    return landing;
  }

  void Drop() {
    const auto landing = std::exchange(landing_, std::nullopt);
    const auto item = std::exchange(grabbed_, std::nullopt);
    const auto folder = std::exchange(drop_, std::nullopt);
    if (!item) return;
    if (!moved_) {
      if (!grabbed_tab_) ClickItem(*item, grabbed_twice_);
      return;
    }
    if (landing) return Place(item->path, *landing);
    if (!folder) return;
    status_.clear();
    const auto name = item->path.substr(item->path.find_last_of('/') + 1);
    Relocate(*item, folder->empty() ? name : *folder + "/" + name);
  }

  // Renames or moves a note or folder, which stays selected.
  // The open notes, and the closed ones, go by their new names.
  void FollowMove(const FolderMove& move) {
    history_.Rename(move.notes);
    for (const auto& [before, after] : move.notes) {
      std::replace(closed_.begin(), closed_.end(), before, after);
      if (auto* tab = TabOf(before)) {
        if (tab->session.Follow(after)) LoadAgain(*tab);
      }
    }
  }

  void ShowMove(const FolderMove& move) {
    FollowMove(move);
    const std::string& now = move.notes.front().second;
    RevealPath(collapsed_, now);
    if (!Editing()) chosen_ = {now, false};
    list_follow_ = true;
    if (Editing()) {
      if (tab_->session.Refresh()) LoadAgain(*tab_);
      Relist();
    } else {
      Reload();
    }
    RefreshOthers();
  }

  // Asks which folder the note goes to.
  void AskFolder() {
    if (BoardShown() || !Target()) {
      status_ = Tr("Choose a note first");
      return;
    }
    moving_ = Marked();
    if (moving_.empty() && target_.folder) {
      status_ = Tr("Rename the folder to move it: / separates folders");
      return;
    }
    if (!Save()) return;
    if (moving_.empty()) moving_.push_back(target_.path);
    back_ = Here();
    mode_ = Mode::kFolders;
    status_.clear();
    wanted_.clear();
    line_cursor_ = 0;
    FillPalette();
  }

  void FillFolders() {
    offers_.clear();
    offered_ = 0;
    for (auto& choice : FoldersFor(workspace_.Tree(), moving_, wanted_)) {
      offers_.push_back({Offer::Kind::kList, std::move(choice.path),
                         std::move(choice.label), ""});
    }
  }

  void AcceptFolder(const std::string& folder) {
    mode_ = back_;
    if (!Save()) return;
    const auto move = workspace_.MoveNotes(moving_, folder);
    marked_.clear();
    if (move.notes.empty()) return;
    ShowMove(move);
    last_move_ = move;
    status_ = AboutMove(move.notes.size(), move.path) +
              Relinked(move.relinked.size()) + "  " +
              (Editing() ? Tr("Ctrl+Z undo") : Tr("u undo"));
  }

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
      FollowMove(move);
    } else {
      std::vector<std::string> changed;
      if (auto* tab = TabOf(item.path)) {
        const std::string before = tab->session.Contents();
        path = tab->session.Rename(name, &changed);
        const std::string& after = tab->session.Contents();
        if (after != before) {
          tab->editor->Load(after, tab->session.ReadOnly(),
                            KeepPlace(before, after, tab->editor->Cursor()));
        }
      } else {
        path = workspace_.Rename(item.path, name, &changed);
      }
      std::replace(closed_.begin(), closed_.end(), item.path, path);
      history_.Rename({{item.path, path}});
      relinked = changed.size();
    }
    RevealPath(collapsed_, path);
    if (!Editing() && !BoardShown()) chosen_ = {path, item.folder};
    list_follow_ = true;
    if (Editing()) {
      if (tab_->session.Refresh()) LoadAgain(*tab_);
      Relist();
    } else {
      Reload();
    }
    RefreshOthers();
    if (path != item.path)
      status_ = Tr("Moved to {0}", path) + Relinked(relinked);
  }

  // Shows the note as it now is on disk, without losing the place.
  void LoadAgain(Tab& tab) {
    tab.editor->Load(tab.session.Contents(), tab.session.ReadOnly(),
                     tab.editor->Cursor());
    MarkMissing(tab);
  }

  void ClickLinks(int x, int y) {
    for (std::size_t i = 0; i < link_boxes_.size(); ++i) {
      if (link_boxes_[i].Contain(x, y)) return FollowRow(i);
    }
  }

  void ClickPreview(int x, int y) {
    if (!tab_->view_box.Contain(x, y)) return;
    LeavePrompt();
    const PreviewTargets& targets = tab_->targets;
    for (std::size_t i = 0; i < targets.tasks.size(); ++i) {
      if (!targets.tasks[i].Contain(x, y)) continue;
      if (tab_->editor->TickTask(i, targets.tasks.size())) return SaveTick();
      status_ = Tr("This task can only be ticked in the editor");
      return;
    }
    for (const auto& link : targets.links) {
      // By value, as opening the note draws other links.
      if (link.box.Contain(x, y)) return Follow(std::string(link.target));
    }
    for (std::size_t i = 0; i < targets.diagrams.size(); ++i) {
      if (!targets.diagrams[i].box.Contain(x, y)) continue;
      const std::size_t which = targets.diagrams[i].index;
      return ShowFigures(false, which);
    }
    for (const auto& table : targets.tables) {
      if (table.box.Contain(x, y)) return ShowFigures(true, table.index);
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
      if (const auto source = tab_->editor->DiagramAt(x, y)) {
        return ShowDiagram(*source);
      }
    }
    if (tab_->editor->PickDate(x, y)) {
      Edit();
      return SetDate();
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
    std::string state;
    state += tab_->session.ReadOnly() ? Tr("Read-only")
             : Dirty()                ? Tr("Unsaved")
                                      : Tr("Saved");
    // On a narrow screen they would cut what the editor has to say.
    const int columns = screen_box_.x_max - screen_box_.x_min + 1;
    if (columns >= 80 || tab_->editor->Message().empty()) {
      state += "  " + Trn(words_, "{0} word", "{0} words");
      state += "  " + tab_->editor->Place();
    }
    // While typing, the mode is the word to find first.
    auto mode = ftxui::text(tab_->editor->ModeName().empty()
                                ? ""
                                : std::string(tab_->editor->ModeName()) + "  ");
    mode = tab_->editor->Typing()
               ? mode | ftxui::bold | ftxui::color(Colours().accent)
               : std::move(mode) | ftxui::color(Colours().muted);
    return ftxui::hbox(
        {ftxui::text("  ") | ftxui::color(Colours().muted), std::move(mode),
         ftxui::text(state + " ") | ftxui::color(Colours().muted)});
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
    if (event == AutosaveEvent()) {
      saving_pause_.Passed();
      return Autosave();
    }
    if (event == Event::CtrlQ || (event == Event::CtrlC && !Editing())) {
      return Quit();
    }
    if (event == Event::Custom) return ShowNews();
    if (event == NotesChangedEvent()) {
      const auto open = OpenIds();
      ShowChanges();
      ShowNews();
      return TellTaken(open);
    }
    const std::string code = event.input();
    quit_armed_ = false;
    if (drop_) status_.clear();
    grabbed_.reset();
    drop_.reset();
    landing_.reset();
    sizing_ = nullptr;
    // While typing, it leaves insert mode first.
    if (event == Event::Escape && ShowsNotice() &&
        (mode_ == Mode::kList || !tab_->editor->Typing())) {
      notice_.clear();
      taken_.clear();
      return;
    }
    if (mode_ == Mode::kAbout) {
      mode_ = Mode::kList;
      return;
    }
    if (mode_ == Mode::kTrouble) {
      mode_ = back_;
      if (event == Event::Return || event == Event::Character('s')) Mend();
      return;
    }
    if (mode_ == Mode::kDelete) {
      mode_ = back_;
      const bool keeping = std::exchange(keeping_, false);
      if (event == Event::Character('y') ||
          (Spoken() == Language::kSpanish && event == Event::Character('s'))) {
        keeping ? Keep() : Trash();
      }
      return;
    }
    if (mode_ == Mode::kName) return HandleName(std::move(event));
    if (mode_ == Mode::kPalette || mode_ == Mode::kFiles ||
        mode_ == Mode::kLists || mode_ == Mode::kOrders ||
        mode_ == Mode::kFolders) {
      return HandlePalette(std::move(event));
    }
    if (mode_ == Mode::kSettings) return HandleSettings(event);
    if (mode_ == Mode::kMenu) return HandleMenu(event);
    if (mode_ == Mode::kSetup) {
      panel_->OnEvent(std::move(event));
      return ClosePanel();
    }
    if (mode_ == Mode::kTrash) {
      trash_->OnEvent(event);
      if (trash_->Closed()) CloseTrash();
      return;
    }
    if (mode_ == Mode::kDevices) {
      devices_->OnEvent(std::move(event));
      return CloseDevices();
    }
    if (mode_ == Mode::kTable) {
      table_->OnEvent(std::move(event));
      return CloseTable();
    }
    if (mode_ == Mode::kDate) return HandleDate(std::move(event));
    if (mode_ == Mode::kBoard && task_) {
      const bool elsewhere =
          event == Event::F10 || event == kMenuKey || event == Event::CtrlG ||
          event == Event::CtrlP || event == Event::CtrlB || IsHomeKey(code) ||
          code == kBackKey || code == kForwardKey || code == "\x1bn";
      if (!elsewhere) {
        // It may be closed by the key.
        const auto task = task_;
        task->OnEvent(std::move(event));
        return;
      }
      if (!CloseTask()) return;
    }
    if (event == Event::F10 || event == kMenuKey) return OpenMenu();
    if (event == Event::CtrlE) return SetDate();
    if (event == Event::CtrlG) return Tasks();
    if (IsHomeKey(code)) return Home();
    if (code == "\x1bn") return NewTask();
    if (code == "\x1b[3;3~" || code == "\x1b\x1b[3~") return ShowTrash();
    if (code == kBackKey) return Back();
    if (code == kForwardKey) return Forward();
    if (mode_ == Mode::kBoard && HandleBoard(event)) return;
    if (event == kReadKey) return SwitchPreview();
    if (event == Event::CtrlP) return QuickOpen();
    if (AsksForCommands(event)) return CommandPalette();
    if (event == Event::CtrlW) return CloseCurrent();
    if (event == Event::CtrlB) return ToggleSidebar();
    if (code == "\x1b[6;5~") return NextTab();
    if (code == "\x1b[5;5~") return PreviousTab();
    if (code == "\x1b[6;6~" || code == "\x1b[1;4C") return MoveTabRight();
    if (code == "\x1b[5;6~" || code == "\x1b[1;4D") return MoveTabLeft();
    if (code == "\x1c") return SplitRight();
    if (event == Event::F6) return NextPane();
    if (code == "\x1b[17;2~") return StepPane(-1);
    if (code == "\x1bv") return SidePreview();
    if (code == "\x1bh") return StartReplace();
    if (code.size() == 2 && code[0] == '\x1b' && code[1] >= '1' &&
        code[1] <= '9') {
      const auto index = static_cast<std::size_t>(code[1] - '1');
      if (index < pane_->tabs.size()) SwitchTo(*pane_->tabs[index]);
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
    if (mode_ == Mode::kDiagram) return HandleDiagram(event);
    HandleList(event);
  }

  void ShowLinks() {
    workspace_.InvalidateIndex();
    links_.clear();
    link_ = 0;
    for (const auto& link : workspace_.Backlinks(tab_->session.Id())) {
      links_.push_back({link.id + ": " + link.text, link.id, link.line});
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
      FollowRow(link_);
    }
  }

  void FollowRow(std::size_t index) {
    // By value, as opening the note changes them.
    const LinkRow row = links_[index];
    const std::string from = tab_->session.Id();
    Follow(row.target);
    if (row.line == 0) return;
    const auto at = StartOfLine(tab_->editor->Text(), row.line);
    if (tab_->session.Id() == from) LeaveFor(at);
    tab_->editor->SetCursor(at);
  }

  // Opens the linked note, creating it if there is none. Editing goes on, and
  // so does reading.
  void Follow(const std::string& target) {
    if (!Save()) return;
    const bool edit = mode_ != Mode::kList;
    const std::string from = tab_->session.Id();
    const auto [id, at, created] = workspace_.OpenLink(from, target);
    query_.clear();
    const auto box = tab_->view_box;
    if (at && id == from) LeaveFor(*at);
    Show(id);
    // Another tab has no size until it is drawn.
    tab_->view_box = box;
    if (edit) {
      tab_->kept = true;
      Edit();
    }
    if (at) {
      tab_->editor->SetCursor(*at);
      ScrollPreview(*tab_, *at);
    }
    if (created) {
      made_ = id;
      made_from_ = from;
      status_ = Tr("Created {0}", id) + "  " +
                (edit ? Tr("Ctrl+Z undo") : Tr("u undo"));
    }
    if (status_.empty()) status_ = Tr("Opened {0}", id);
  }

  // Takes back the note that following a link has just made, or a move.
  bool Unmake() {
    if (const auto moved = std::exchange(last_move_, std::nullopt)) {
      if (!Save()) return true;
      ShowMove(workspace_.MoveBack(*moved));
      const auto count = moved->notes.size();
      status_ = count == 1
                    ? Tr("Moved to {0}", moved->notes.front().first)
                    : Trn(count, "{0} note is back", "{0} notes are back");
      return true;
    }
    const std::string id = std::exchange(made_, {});
    if (id.empty() || tab_->session.Id() != id || Dirty()) return false;
    if (!workspace_.TakeBackLinked(id)) return false;
    const bool edit = Editing();
    Show(made_from_);
    if (auto* tab = TabOf(id)) Drop(*tab);
    Relist();
    if (edit) Edit();
    status_ = Tr("Moved to the trash: {0}", id);
    return true;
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
    status_ = tab_->session.ReadOnly() ? Tr("Read-only: not a text note") : "";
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
      rows.push_back(
          text(" " + (backlinks ? Tr("Linked from") : Tr("Links to"))) | bold);
      const auto before = rows.size();
      for (std::size_t i = 0; i < links_.size(); ++i) {
        if ((links_[i].line > 0) != backlinks) continue;
        auto row = text("   " + Printable(links_[i].label));
        if (i == link_)
          row = row | color(Colours().accent) | inverted | focus |
                reflect(cursor_box_);
        rows.push_back(row | reflect(link_boxes_[i]));
      }
      if (rows.size() == before) {
        rows.push_back(text("   " + Tr("Nothing")) | color(Colours().muted));
      }
      rows.push_back(text(""));
    }
    return vbox(std::move(rows)) | yframe;
  }

  void HandleList(const Event& event) {
    status_.clear();
    list_follow_ = true;
    if (ChooseWelcome(event)) return;
    if (event == Event::ArrowUp || event == Event::Character('k')) {
      Move(-1);
    } else if (event == Event::ArrowDown || event == Event::Character('j')) {
      Move(1);
    } else if (event == Event::ArrowLeft || event == Event::ArrowRight) {
      Turn(event == Event::ArrowRight);
    } else if (event == Event::Return) {
      if (chosen_.folder && !rows_.empty()) {
        Fold(chosen_.path);
      } else if (Searching()) {
        OpenFound();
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
    } else if (event == Event::PageDown && Reading(*tab_)) {
      ScrollPreview(*tab_, PageStep());
    } else if (event == Event::PageUp && Reading(*tab_)) {
      ScrollPreview(*tab_, -PageStep());
    } else if (event == Event::PageDown || event == Event::PageUp) {
      tab_->editor->Scroll(event == Event::PageDown ? 1 : -1);
    } else if (event == Event::Character(' ')) {
      MarkNote();
    } else if (event == Event::Escape && !marked_.empty()) {
      marked_.clear();
    } else if (event == Event::Escape && !query_.empty()) {
      BringFoldersBack();
    } else if (event == Event::Character(':')) {
      AskCommand();
    } else if (event.is_character()) {
      for (const auto& action : Actions()) {
        if (action.key != 0 && event.input() == std::string(1, action.key)) {
          return (this->*action.run)();
        }
      }
    }
  }

  // Whether the notice has the row above the keys.
  bool ShowsNotice() const {
    return !notice_.empty() && status_.empty() &&
           (mode_ == Mode::kList ||
            (mode_ == Mode::kEditor && tab_->editor->VimPrompt().empty()));
  }

  void ShowNews() {
    if (!host_.news) return;
    auto news = host_.news();
    std::move(news.removals.begin(), news.removals.end(),
              std::back_inserter(removals_));
    if (!news.notice.empty()) {
      notice_ = std::move(news.notice);
      taken_.clear();
      status_.clear();
    }
    // Elsewhere it would get in the way of what is being asked.
    if (!news.text.empty() && notice_.empty() &&
        (mode_ == Mode::kList || mode_ == Mode::kEditor)) {
      status_ = std::move(news.text);
    }
  }

  std::vector<std::string> OpenIds() {
    std::vector<std::string> open;
    for (const auto* tab : AllTabs()) {
      if (!tab->session.Id().empty()) open.push_back(tab->session.Id());
    }
    return open;
  }

  // Of the notes that were open, those that another device deleted.
  void TellTaken(std::vector<std::string> before) {
    const auto open = OpenIds();
    std::erase_if(before, [&](const auto& id) {
      return std::find(open.begin(), open.end(), id) != open.end();
    });
    auto taken = sync::TakenAway(std::exchange(removals_, {}), before);
    if (!taken) return;
    notice_ = std::move(taken->text);
    taken_ = std::move(taken->deletions);
    status_.clear();
  }

  // Unsaved edits are left alone; saving them makes a conflict copy if needed.
  void ShowChanges() {
    // A disk that is not connected closes nothing.
    if (IsMissing(workspace_.Root())) return;
    workspace_.InvalidateIndex();
    if (Dirty()) return;
    RefreshOthers();
    // The listed links may no longer be right.
    if (mode_ == Mode::kLinks) mode_ = Mode::kList;
    if (mode_ == Mode::kList || mode_ == Mode::kSearch) {
      Reload();
      // The list may have gone on to the neighbour of one that is gone.
      return RefreshOthers();
    }
    const std::string id = tab_->session.Id();
    const bool changed = tab_->session.Refresh();
    Relist();
    if (!id.empty() && tab_->session.Id().empty()) {
      mode_ = Mode::kList;
      Drop(*tab_);
      strayed_ = strayed_ && pane_->tabs.empty();
      Reload();
      status_ = Tr("Removed elsewhere: {0}", id);
    } else if (changed) {
      LoadAgain(*tab_);
      tab_->editor->SetEditing(Editing());
    }
  }

  void HandleEditor(const Event& event) {
    status_.clear();
    if (event == Event::CtrlZ && Unmake()) return;
    if (event == kFollow || event == Event::F12) {
      FollowLink();
    } else if (event == Event::CtrlS) {
      SaveNote();
    } else if (event == Event::CtrlT) {
      if (!tab_->session.ReadOnly()) mode_ = Mode::kFormat;
    } else {
      const bool typed = tab_->editor->Typing();
      if (!tab_->editor->OnEvent(event) && event == Event::Escape) {
        tab_->editor->FinishDate();
        if (Save()) Leave();
      } else if (typed && !tab_->editor->Typing()) {
        Save();
      }
    }
    // Only now, as the editor that asked goes away with its tab.
    if (const auto typed = std::exchange(typed_, std::nullopt)) Run(*typed);
  }

  void HandleFormat(const Event& event) {
    const std::string& key = event.input();
    PickFormat(event.is_character() && key.size() == 1 ? key[0] : '\0');
  }

  void PickFormat(char key) {
    mode_ = Mode::kEditor;
    if (key == 'x') return tab_->editor->ToggleTask();
    if (key == 't') return Table();
    for (const auto& choice : kFormats) {
      if (key == choice.key) return tab_->editor->Apply(choice.format);
    }
  }

  // The field of the row to find that takes the keys.
  const ftxui::Component& Finding() const { return writing_ ? with_ : find_; }

  void StartReplace() {
    StartFind();
    replacing_ = mode_ == Mode::kFind;
  }

  void StartFind() {
    if (!EditNote()) return;
    mode_ = Mode::kFind;
    replacing_ = writing_ = false;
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
    if (replacing_ && (event == Event::Tab || event == Event::TabReverse)) {
      writing_ = !writing_;
      line_cursor_ =
          static_cast<int>((writing_ ? replacement_ : needle_).size());
      return;
    }
    if (replacing_ && event == kAltA) {
      const int count = tab_->editor->ReplaceMatches(needle_, replacement_);
      status_ = (count == 0 ? Tr("Not found")
                            : Trn(count, "1 replaced", "{0} replaced")) +
                " ";
      return;
    }
    if (event == Event::ArrowUp) {
      forward = false;
    } else if (writing_ && event == Event::Return) {
      tab_->editor->ReplaceMatch(needle_, replacement_);
      stay = true;
    } else if (event != Event::ArrowDown && event != Event::Return) {
      const std::string before = needle_;
      Finding()->OnEvent(std::move(event));
      if (needle_ == before) return;
      stay = true;
    }
    const bool found = tab_->editor->Find(needle_, forward, stay);
    status_ = found ? "" : Tr("Not found") + " ";
  }

  void Paste(std::string text) {
    if (mode_ == Mode::kSetup) return panel_->Paste(std::move(text));
    if (mode_ == Mode::kDevices) return devices_->Paste(std::move(text));
    if (mode_ == Mode::kTable) return table_->Paste(text);
    if (mode_ == Mode::kBoard && task_) return task_->Paste(text);
    if (mode_ == Mode::kEditor) return tab_->editor->Paste(text);
    const auto field = mode_ == Mode::kSearch    ? search_
                       : mode_ == Mode::kName    ? name_
                       : mode_ == Mode::kFind    ? Finding()
                       : mode_ == Mode::kPalette ? palette_
                       : mode_ == Mode::kFiles   ? palette_
                       : mode_ == Mode::kLists   ? palette_
                       : mode_ == Mode::kOrders  ? palette_
                       : mode_ == Mode::kFolders ? palette_
                                                 : nullptr;
    // In the list the text would be taken for commands.
    if (field == nullptr && mode_ != Mode::kDate) return;
    text.resize(std::min(text.find('\n'), text.size()));
    if (mode_ == Mode::kDate) {
      return HandleDate(Event::Character(std::move(text)));
    }
    field->OnEvent(Event::Character(std::move(text)));
    if (mode_ == Mode::kSearch) SearchTyped();
    if (mode_ == Mode::kPalette || mode_ == Mode::kFiles ||
        mode_ == Mode::kLists || mode_ == Mode::kOrders ||
        mode_ == Mode::kFolders)
      FillPalette();
  }

  void Autosave() {
    if (Dirty()) Save();
    if (Now().day != day_) RefreshBoard();
    // It would take the place of trying again.
    if (unsaved_.empty()) WaitForMidnight();
  }

  // What is due changes then. Whatever is scheduled before it asks again.
  void WaitForMidnight() {
    if (!host_.schedule) return;
    const auto left = std::chrono::hours(24) - Now().time;
    host_.schedule(static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(left).count()));
  }

  static void ScrollPreview(Tab& tab, int rows) {
    // The end marker is drawn only once the last line is on screen.
    if (rows > 0 && tab.end_box.y_min <= tab.end_box.y_max) return;
    tab.scroll = std::max(0, tab.scroll + rows);
  }

  int PageStep() const {
    return std::max(1, tab_->view_box.y_max - tab_->view_box.y_min - 1);
  }

  Element RenderedView(Tab& tab, int columns) {
    // Reading the note again on every frame would make moving around lag.
    if (tab.parsed != tab.editor->Text()) {
      tab.parsed = tab.editor->Text();
      tab.blocks = markdown::Parse(tab.parsed);
      markdown::MarkMissing(tab.blocks, tab.missing);
    }
    return RenderMarkdown(tab.blocks, tab.targets, diagrams_, columns);
  }

  // Shows a place of the formatted note a few rows from the top.
  void ScrollPreview(Tab& tab, std::size_t at) {
    const int columns = tab.view_box.x_max - tab.view_box.x_min + 1;
    if (columns <= 0) return;
    auto above = markdown::Parse(tab.editor->Text());
    above.erase(std::find_if(above.begin(), above.end(),
                             [&](const markdown::Block& block) {
                               return block.begin && *block.begin >= at;
                             }),
                above.end());
    tab.scroll = RowsTo(above, columns);
    tab.brought = {at, tab.scroll};
  }

  // The first row to show for what comes after some blocks.
  int RowsTo(const std::vector<markdown::Block>& above, int columns) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    if (above.empty()) return 0;
    PreviewTargets targets;
    auto drawn = RenderMarkdown(above, targets, diagrams_, columns) |
                 size(WIDTH, EQUAL, columns);
    const int rows = Dimension::Fit(drawn, /*extend_beyond_screen=*/true).dimy;
    return std::max(rows - 2, 0);
  }

  // The place of the formatted note that is in sight.
  std::size_t ReadHere(Tab& tab) {
    const int columns = tab.view_box.x_max - tab.view_box.x_min + 1;
    if (tab.scroll == tab.brought.second || columns <= 0) {
      return tab.brought.first;
    }
    const auto blocks = markdown::Parse(tab.editor->Text());
    std::size_t first = 0;
    std::size_t after = blocks.size();
    while (after - first > 1) {
      const auto middle = first + (after - first) / 2;
      const std::vector above(
          blocks.begin(), blocks.begin() + static_cast<std::ptrdiff_t>(middle));
      (RowsTo(above, columns) <= tab.scroll ? first : after) = middle;
    }
    while (first > 0 && !blocks[first].begin) --first;
    return blocks.empty() ? 0 : blocks[first].begin.value_or(0);
  }

  // Where the user is, if in a note.
  std::optional<NotePlace> PlaceNow() {
    if (tab_->session.Id().empty()) return std::nullopt;
    const bool reads = Reading(*tab_) && !tab_->editor->Editing();
    return PlaceIn(tab_->session.Id(), tab_->editor->Text(),
                   reads ? ReadHere(*tab_) : tab_->editor->InSight());
  }

  // Call these before a jump, to another note or to a place of the same one.
  // Going through the list only glances at notes.
  void LeaveNote(bool glance = false) {
    if (auto here = PlaceNow()) history_.Leave(std::move(*here), glance);
  }
  void LeaveFor(std::size_t at, bool glance = false) {
    auto here = PlaceNow();
    if (!here) return;
    history_.LeaveFor(std::move(*here),
                      PlaceIn(tab_->session.Id(), tab_->editor->Text(), at),
                      glance);
  }

  void Back() { Return(/*forward=*/false); }
  void Forward() { Return(/*forward=*/true); }

  // Goes to the place before or after in the history.
  void Return(bool forward) {
    // The note that was left is right below the tasks.
    if (mode_ == Mode::kBoard && !forward && !tab_->session.Id().empty()) {
      return LeaveBoard();
    }
    if (mode_ == Mode::kBoard && !CloseTask()) return;
    if (Editing()) tab_->editor->FinishDate();
    if (!Save()) return;
    status_.clear();
    const auto now = PlaceNow();
    const auto& root = workspace_.Root();
    const auto to =
        forward ? history_.Forward(now, root) : history_.Back(now, root);
    if (!to) {
      status_ = forward ? Tr("Nothing to go forward to")
                        : Tr("Nothing to go back to");
      return;
    }
    if (mode_ == Mode::kBoard) LeaveBoard();
    mode_ = Editing() ? Mode::kEditor : Mode::kList;
    const auto box = tab_->view_box;
    if (to->id != tab_->session.Id()) OpenTab(to->id);
    if (tab_->session.Id() != to->id) return;
    // Another tab has no size until it is drawn.
    if (tab_->view_box.IsEmpty()) tab_->view_box = box;
    ShowTab();
    // If it is as it was left, nothing moves.
    const auto here = PlaceNow();
    const auto at = FindPlace(tab_->editor->Text(), *to);
    if (here && PlaceIn(to->id, tab_->editor->Text(), at).line != here->line) {
      GoToFound(at);
    }
  }

  Element PreviewView(Tab& tab, int columns) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    // The frame centres the focused line, so aim half a view further down.
    const int middle =
        tab.scroll + (tab.view_box.y_max - tab.view_box.y_min) / 2;
    tab.end_box = {0, 0, 0, -1};
    return vbox({RenderedView(tab, columns), text("") | reflect(tab.end_box)}) |
           focusPosition(0, middle) | yframe | reflect(tab.view_box);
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
      // With nothing typed there is only the list to go to.
      if (!Searching()) mode_ = Mode::kList;
      if (Searching()) OpenFound();
    } else if (event == Event::Escape) {
      mode_ = Mode::kList;
      BringFoldersBack();
    } else {
      const std::string before = query_;
      search_->OnEvent(std::move(event));
      if (query_ != before) SearchTyped();
    }
  }

  // Shows what is found from the top, or the folders once nothing is typed.
  void SearchTyped() {
    if (!Searching()) {
      if (!before_) return;
      std::string typed = query_;
      BringFoldersBack();
      query_ = std::move(typed);
      return;
    }
    if (!before_) before_ = {chosen_, tab_->session.Id(), list_top_};
    chosen_ = {};
    selected_ = 0;
    list_top_ = 0;
    list_follow_ = true;
    List();
  }

  // The folders as they were before searching, with the note that is open now.
  void BringFoldersBack() {
    query_.clear();
    const auto before = std::exchange(before_, std::nullopt);
    if (before) {
      const std::string open = tab_->session.Id();
      chosen_ = open == before->open ? before->chosen : Item{open};
      list_top_ = before->top;
    }
    Reload();
    if (before) list_follow_ = false;
  }

  // Where the selected row leads to in its note.
  std::optional<std::size_t> FoundAt() {
    const ListRow& row = rows_[selected_];
    return row.at ? row.at : PlaceFound(workspace_, query_, row.path);
  }

  // Goes to a place of the open note, in the formatted text too.
  void GoToFound(std::optional<std::size_t> at) {
    if (!at) return;
    tab_->editor->SetCursor(*at);
    ScrollPreview(*tab_, *at);
  }

  // Opens the selected row of what was found, ready to type there.
  void OpenFound() {
    if (selected_ >= rows_.size()) return;
    const auto at = FoundAt();
    const auto box = tab_->view_box;
    const std::string id = chosen_.path;
    if (at && id == tab_->session.Id()) LeaveFor(*at);
    if (id != tab_->session.Id()) Open(id);
    if (tab_->session.Id() != id) return;
    // Another tab has no size until it is drawn.
    tab_->view_box = box;
    tab_->kept = true;
    Edit();
    GoToFound(at);
  }

  void HandleName(Event event) {
    if (event == Event::Escape) {
      mode_ = back_;
      status_.clear();
    } else if (event == Event::Tab && naming_ == Naming::kExport) {
      const auto next = static_cast<std::size_t>(
          &pdf::NameOf(profile_) - std::begin(pdf::kProfiles) + 1);
      profile_ = pdf::kProfiles[next % std::size(pdf::kProfiles)].profile;
    } else if (event == Event::Return && naming_ == Naming::kFolder) {
      const auto path = workspace_.CreateFolder(name_text_);
      mode_ = Mode::kList;
      query_.clear();
      RevealPath(collapsed_, path);
      chosen_ = {path, true};
      list_follow_ = true;
      Reload();
      status_ = Tr("Created folder {0}", path);
    } else if (event == Event::Return && naming_ == Naming::kRename) {
      status_.clear();
      try {
        mode_ = back_;
        if (mode_ == Mode::kBoard) {
          RenameList();
        } else {
          Relocate(target_, name_text_);
        }
      } catch (...) {
        mode_ = Mode::kName;
        throw;
      }
    } else if (event == Event::Return && naming_ == Naming::kCommand) {
      mode_ = back_;
      RunFromList(name_text_);
    } else if (event == Event::Return && naming_ == Naming::kExport) {
      ExportPdf();
    } else if (event == Event::Return && naming_ == Naming::kSaveCopy) {
      SaveCopy();
    } else if (event == Event::Return && naming_ == Naming::kBringBack) {
      BringBackCopy();
    } else if (event == Event::Return && naming_ == Naming::kOpen) {
      OpenFolder();
    } else if (event == Event::Return && naming_ == Naming::kTask) {
      AddTask();
    } else if (event == Event::Return && naming_ == Naming::kList) {
      const auto id = workspace_.CreateTaskList(name_text_);
      ShowTasks({TaskScope::Kind::kNote, id});
      status_ = Tr("Created {0}", TaskListName(id));
    } else if (event == Event::Return) {
      CreateNote(name_text_);
    } else {
      name_->OnEvent(std::move(event));
    }
  }

  void AskName(Naming naming) {
    if (!Save()) return;
    back_ = Here();
    name_text_.clear();
    if (naming == Naming::kRename) {
      name_text_ =
          back_ == Mode::kBoard ? TaskListName(target_.path) : target_.path;
    } else if (back_ == Mode::kList && chosen_.folder && !rows_.empty()) {
      name_text_ = chosen_.path + "/";
    }
    naming_ = naming;
    mode_ = Mode::kName;
    status_.clear();
    line_cursor_ = static_cast<int>(name_text_.size());
  }

  void Run(const TypedCommand& command) {
    if (!command.argument.empty()) return OpenPalette(command.argument);
    const auto actions = Actions();
    const auto action =
        std::find_if(actions.begin(), actions.end(), [&](const Action& known) {
          return known.id == command.id;
        });
    if (action != actions.end()) (this->*action->run)();
  }

  // Those used to Vim press Esc once more than needed, and then `:`.
  void AskCommand() {
    AskName(Naming::kCommand);
    name_text_.clear();
    line_cursor_ = 0;
  }

  void RunFromList(const std::string& typed) {
    status_.clear();
    if (typed.empty()) return;
    auto command = CommandTyped(typed);
    if (!command) {
      status_ = Tr("Not a command: {0}", typed);
      return;
    }
    // There is no note to close here, only the app.
    if (command->id == CommandId::kCloseTab) command->id = CommandId::kQuit;
    Run(*command);
  }

  void AskExport() {
    if (!Target()) return;
    if (target_.folder) {
      status_ = Tr("Choose a note first");
      return;
    }
    AskName(Naming::kExport);
    if (mode_ != Mode::kName) return;
    name_text_ = ShortPath(pdf::UsualPath(target_.path));
    line_cursor_ = static_cast<int>(name_text_.size());
    replaced_.clear();
    profile_ = pdf::LastProfile(workspace_.Root());
  }

  pdf::Exporter& SharedExporter() {
    std::error_code ignored;
    if (!exporter_) {
      exporter_ = std::make_unique<pdf::Exporter>(
          pdf::FontsOf(std::filesystem::read_symlink("/proc/self/exe", ignored)
                           .parent_path()));
    }
    return *exporter_;
  }

  // Never over another one, which may be of other notes.
  std::filesystem::path SaveSheet(const std::string& key) {
    const auto path = RecoverySheetPath();
    SaveRecoverySheet(SharedExporter(), key, workspace_.Root(), path);
    return path;
  }

  void ExportPdf() {
    const auto path = pdf::PathOf(name_text_, target_.path);
    std::error_code ignored;
    if (path != replaced_ && std::filesystem::exists(path, ignored)) {
      replaced_ = path;
      status_ = Tr("It exists: ⏎ again replaces it");
      return;
    }
    const auto text = workspace_.Read(target_.path);
    if (!text) throw std::runtime_error(Tr("This note is no longer there"));
    const auto document =
        SharedExporter().Export({workspace_.Root(), target_.path, *text},
                                pdf::FormatOf(profile_, workspace_.Root()));
    pdf::Save(path, document);
    RememberExportFolder(path.parent_path());
    RememberExportProfile(pdf::NameOf(profile_).key);
    mode_ = back_;
    status_ = Trn(static_cast<std::size_t>(document.pages),
                  "Exported to {1}, {0} page", "Exported to {1}, {0} pages",
                  ShortPath(path));
    if (!document.problems.empty()) status_ += ". " + document.problems[0];
  }

  void AskSaveCopy() { AskFile(Naming::kSaveCopy, UsualCopyPath()); }

  // The one that was just saved, if it was.
  void AskBringBack() { AskFile(Naming::kBringBack, UsualCopyPath()); }

  void AskFile(Naming naming, const std::filesystem::path& usual) {
    AskName(naming);
    if (mode_ != Mode::kName) return;
    name_text_ = ShortPath(usual);
    line_cursor_ = static_cast<int>(name_text_.size());
    replaced_.clear();
  }

  void SaveCopy() {
    const auto path = CopyPathOf(name_text_);
    std::error_code ignored;
    if (path != replaced_ && std::filesystem::exists(path, ignored)) {
      replaced_ = path;
      status_ = Tr("It exists: ⏎ again replaces it");
      return;
    }
    const auto copied = workspace_.SaveCopy(path);
    RememberExportFolder(path.parent_path());
    mode_ = back_;
    status_ = Told(copied, ShortPath(path));
  }

  void BringBackCopy() {
    const auto brought = workspace_.BringBackCopy(TypedPath(name_text_));
    mode_ = back_;
    Reload();
    status_ = Told(brought);
  }

  void CreateNote(const std::string& name) {
    const auto id = workspace_.Create(name);
    query_.clear();
    Show(id);
    tab_->kept = true;
    Edit();
    tab_->editor->SetCursor(tab_->editor->Text().size());
    status_ = Tr("Created {0}", id);
  }

  // What a command about notes means: the one being edited, or the selection.
  bool Target() {
    if (BoardShown()) {
      const auto& id = board_.Scope().id;
      target_ = {id, false};
      if (id != kInbox && IsTaskList(id)) return true;
      // Never the one of the list of notes, which is not in sight.
      status_ = Tr("Choose a note first");
      return false;
    }
    target_ = Editing() ? Item{tab_->session.Id(), false} : chosen_;
    if (Editing() || !rows_.empty()) return true;
    status_ = Tr("Nothing is selected");
    return false;
  }

  // The versions besides the chosen one, or none after telling why.
  std::vector<std::string> Others() {
    if (!Target()) return {};
    auto others = target_.folder ? std::vector<std::string>()
                                 : workspace_.OtherVersions(target_.path);
    if (others.empty()) status_ = Tr("This note has only one version");
    return others;
  }

  void OtherVersion() {
    const auto others = Others();
    if (others.empty() || !Save()) return;
    // With several, each time the next one.
    const auto next =
        std::upper_bound(others.begin(), others.end(), target_.path);
    mode_ = Mode::kList;
    query_.clear();
    Show(next == others.end() ? others.front() : *next);
  }

  void AskKeep() {
    if (Others().empty()) return;
    back_ = Here();
    keeping_ = true;
    mode_ = Mode::kDelete;
  }

  void Keep() {
    const auto others = Others();
    if (others.empty() || !Save()) return;
    const std::string id = target_.path;
    mode_ = Mode::kList;
    tab_->editor->SetEditing(false);
    const auto kept = workspace_.KeepVersion(id);
    for (const auto& gone : others) {
      if (auto* tab = TabOf(gone)) Drop(*tab);
    }
    if (kept != id) {
      if (auto* tab = TabOf(id)) Drop(*tab);
    }
    query_.clear();
    Show(kept);
    status_ = Tr("Only one version of {0} is left", kept);
  }

  void AskTrash() {
    if (const auto marked = Marked(); !marked.empty()) {
      return TrashNotes(marked);
    }
    if (!Target()) return;
    back_ = Here();
    if (target_.folder) {
      std::error_code error;
      const auto folder = workspace_.Root() / PathFromUtf8(target_.path);
      if (std::filesystem::is_empty(folder, error) && !error) {
        // Nothing is lost, so nothing is asked.
        workspace_.RemoveFolder(target_.path);
        collapsed_.erase(target_.path);
        Reload();
        status_ = Tr("Removed folder {0}", target_.path);
        return;
      }
      const auto notes = workspace_.Notes();
      target_notes_ = static_cast<std::size_t>(
          std::count_if(notes.begin(), notes.end(), [this](const auto& id) {
            return id.starts_with(target_.path + "/");
          }));
    } else {
      // One note is back with one key, so nothing is asked.
      return Trash();
    }
    mode_ = Mode::kDelete;
  }

  void TrashNotes(const std::vector<std::string>& ids) {
    if (!Save()) return;
    last_gone_ = workspace_.TrashNotes(ids);
    marked_.clear();
    for (const auto& id : ids) {
      if (auto* tab = TabOf(id)) Drop(*tab);
    }
    Reload();
    status_ = Trn(last_gone_.size(), "{0} note moved to the trash",
                  "{0} notes moved to the trash") +
              "  " + Tr("u undo");
  }

  // Brings back those that went together.
  bool BringBack() {
    if (last_gone_.empty()) return false;
    std::size_t back = 0;
    for (const auto& deletion : std::exchange(last_gone_, {})) {
      const auto restored = workspace_.RestoreTrashed(deletion);
      if (!restored) continue;
      ++back;
      RevealPath(collapsed_, restored->path);
      chosen_ = {restored->path, false};
    }
    list_follow_ = true;
    strayed_ = true;
    Reload();
    status_ = Trn(back, "{0} note is back", "{0} notes are back");
    return true;
  }

  void Trash() {
    if (!Save()) return;
    if (!BoardShown()) mode_ = Mode::kList;
    tab_->editor->SetEditing(false);
    const std::string path = target_.path;
    if (target_.folder) {
      gone_ = workspace_.TrashFolder(path);
      // Looking again each time, as showing a neighbour may close it too.
      const auto inside = [&] {
        for (auto* tab : AllTabs()) {
          if (tab->session.Id().starts_with(path + "/")) return tab;
        }
        return static_cast<Tab*>(nullptr);
      };
      while (auto* tab = inside()) Drop(*tab);
    } else {
      const auto gone = workspace_.Trash(path);
      if (!gone) return;
      gone_ = *gone;
      if (auto* tab = TabOf(path)) Drop(*tab);
    }
    Reload();
    status_ = Tr("Moved to the trash: {0}", path);
    status_ += "  " + Tr("u undo");
  }

  // Puts back the list that was just moved to the trash.
  void RestoreList() {
    const auto restored = workspace_.RestoreTrashed(std::exchange(gone_, {}));
    if (restored) ShowTasks({TaskScope::Kind::kNote, restored->path});
    status_ = restored ? Tr("Restored {0}", restored->path)
                       : Tr("It is no longer in the trash");
  }

  void ShowTrash() {
    if (!Save()) return;
    status_.clear();
    if (Editing()) Leave();
    trash_ = std::make_unique<TrashPanel>(workspace_, diagrams_);
    mode_ = Mode::kTrash;
  }

  void CloseTrash() {
    trash_.reset();
    mode_ = Mode::kList;
    Reload();
  }

  void RestoreTrashed() {
    if (!Save() || Unmake() || BringBack()) return;
    const bool edit = Editing();
    std::optional<Restored> restored;
    if (taken_.empty()) {
      restored = workspace_.RestoreLast();
    } else {
      // It is what the notice offers.
      for (const auto& deletion : std::exchange(taken_, {})) {
        if (auto back = workspace_.RestoreTrashed(deletion)) {
          restored = std::move(back);
        }
      }
      notice_.clear();
    }
    if (!restored) {
      status_ = Tr("There is nothing to restore");
      return;
    }
    query_.clear();
    if (edit) Leave();
    mode_ = Mode::kList;
    if (restored->folder) {
      RevealPath(collapsed_, restored->path);
      chosen_ = {restored->path, true};
      list_follow_ = true;
      Relist();
    } else {
      Show(restored->path);
      tab_->kept = true;
      if (edit) Edit();
    }
    status_ = Tr("Restored {0}", restored->path);
  }

  void StartSearch() {
    if (!Save()) return;
    mode_ = Mode::kSearch;
    workspace_.InvalidateIndex();
    line_cursor_ = static_cast<int>(query_.size());
    Reload();
  }

  // Searches the list for something typed elsewhere.
  void SearchFor(std::string query) {
    if (BoardShown()) LeaveBoard();
    FocusList();
    StartSearch();
    if (mode_ != Mode::kSearch) return;
    query_ = std::move(query);
    line_cursor_ = static_cast<int>(query_.size());
    SearchTyped();
  }

  void NewNote() { AskName(Naming::kNote); }
  void NewFolder() { AskName(Naming::kFolder); }

  void Rename() {
    if (Target()) AskName(Naming::kRename);
  }

  void SaveNote() {
    if (NoteOpen() && Save() && status_.empty()) {
      status_ = Tr("Saved {0}", tab_->session.Id());
    }
  }

  void Duplicate() {
    if (!Target()) return;
    if (target_.folder) {
      status_ = Tr("Only notes can be copied");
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
    status_ = Tr("Created {0}", copy);
  }

  // Whether the folder was synchronized, or tried.
  bool Connected() const {
    if (!host_.status || host_.status().empty()) return false;
    return !host_.sync || host_.sync().state != sync::AutoState::kOff;
  }

  // The first row: the note and how the notes are. The folder, only if it is
  // not the usual one, and the hint about the menu give way to them.
  Element Heading(const std::string& open) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const std::string status = host_.status ? Printable(host_.status()) : "";
    const std::string menu = Tr("Alt+M menu");
    const std::string folder =
        IsNotesFolder(workspace_.Root())
            ? ""
            : Printable(ShortPath(HostPath(workspace_.Root(), {})));
    // With the border, the name of the app and the spaces between them.
    int room =
        screen_box_.x_max - screen_box_.x_min + 1 - 14 - string_width(status);
    const bool home = HomeShown();
    std::string places[] = {Tr("Home"), Tr("Notes"), Tr("Tasks")};
    if (const auto count = board_.Count(); count > 0) {
      places[2] += " " + std::to_string(count);
    }
    const bool on[] = {home, !BoardShown(), BoardShown() && !home};
    for (const auto& place : places) room -= string_width(place) + 2;
    // The place says it already.
    const std::string name =
        home || open.empty() || room < 8
            ? ""
            : ShortenName({Printable(open), {}}, room - 2).text;
    if (!name.empty()) room -= string_width(name) + 2;
    const auto fits = [&room](const std::string& part) {
      const int width = string_width(part) + 2;
      if (part.empty() || width > room) return false;
      room -= width;
      return true;
    };
    menu_word_ = {0, -1, 0, -1};
    state_box_ = {0, -1, 0, -1};
    Elements parts{text(" Mandu'a ") | bold | color(Colours().accent)};
    for (std::size_t i = 0; i < std::size(places); ++i) {
      auto place = text(" " + places[i] + " ") | reflect(places_[i]);
      if (on[i]) {
        place = place | bold | color(Colours().accent) | inverted;
      }
      parts.push_back(std::move(place));
    }
    if (fits(menu)) {
      parts.push_back(text("  "));
      parts.push_back(text(menu) | reflect(menu_word_));
    }
    if (!name.empty()) parts.push_back(text("  " + name));
    parts.push_back(filler());
    if (fits(folder)) parts.push_back(text(" " + folder + " "));
    if (!status.empty()) {
      const bool failed =
          host_.sync && (host_.sync().state == sync::AutoState::kFailed ||
                         CountTrouble(host_.sync().report) > 0);
      parts.push_back(text(" " + status + " ") |
                      color(failed ? Colours().warning : Colours().muted) |
                      reflect(state_box_));
    }
    return hbox(std::move(parts)) | color(Colours().muted);
  }

  // Synchronizes, or tells what is wrong if something is.
  void SyncNow() {
    if (!Connected() && !sync::DeviceJob(workspace_.Root()).ready()) {
      return Devices();
    }
    if (host_.sync) {
      auto trouble = sync::Explain(workspace_.Root(), host_.sync(),
                                   std::chrono::system_clock::now());
      if (trouble && mode_ != Mode::kTrouble) {
        if (!Save()) return;
        trouble_ = std::move(*trouble);
        back_ = Here();
        status_.clear();
        mode_ = Mode::kTrouble;
        return;
      }
    }
    if (host_.request) host_.request();
  }

  // Does what the page about it offers.
  void Mend() {
    if (trouble_.action == sync::Trouble::Action::kConnect) return Devices();
    if (host_.request) host_.request();
  }

  Element TroubleView() const {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Elements lines{text(trouble_.title) | bold | color(Colours().warning),
                   text("")};
    for (const auto& file : trouble_.files) {
      if (!file.path.empty())
        lines.push_back(text(Printable(file.path)) | bold);
      lines.push_back(paragraph(Printable(file.reason)));
      lines.push_back(text(""));
    }
    for (const auto& part : trouble_.text) {
      lines.push_back(paragraph(Printable(part)));
      lines.push_back(text(""));
    }
    lines.push_back(text(trouble_.last) | color(Colours().muted));
    return vbox(std::move(lines)) | yframe;
  }

  // What sets up a computer that is always on; null if this one cannot.
  std::shared_ptr<sync::ServerSetup> Server(sync::ServerPurpose purpose) {
    if (!server_ && sync::ServerSetup::IsPossible()) {
      server_ = std::make_shared<sync::ServerSetup>(
          workspace_.Root(), host_.wake, sync::KdfCost(),
          sync::ServerSetupOptions(), purpose);
    }
    return server_;
  }

  // It goes on with its panel closed.
  void FollowServer() {
    if (!server_ || panel_) return;
    const auto state = server_->State();
    if (state.busy) return;
    // This computer stops serving the notes at once.
    if (state.step == sync::ServerStep::kDone && host_.request) host_.request();
    // If it failed, it is told when its panel is opened again.
    if (state.error.empty()) server_.reset();
  }

  void OpenPanel(SetupPanel::Purpose purpose) {
    if (!Save()) return;
    status_.clear();
    panel_ = std::make_shared<SetupPanel>(
        workspace_.Root(), purpose,
        SetupPanel::Host{host_.wake, host_.request, host_.copy, host_.sync,
                         [this](const std::string& key) {
                           return SaveSheet(key);
                         },
                         [this](sync::ServerPurpose purpose) {
                           return Server(purpose);
                         }});
    Add(panel_);
    back_ = Editing() ? Mode::kEditor : Mode::kList;
    mode_ = Mode::kSetup;
  }

  // Once the user is done with it.
  void ClosePanel() {
    if (!panel_->Closed()) return;
    panel_->Detach();
    panel_.reset();
    // If it served the notes meanwhile, this goes on with it.
    if (host_.request && sync::DeviceJob(workspace_.Root()).ready()) {
      host_.request();
    }
    mode_ = back_;
    Relist();
  }

  void Devices() {
    const auto& root = workspace_.Root();
    if (sync::MustConnect(root)) {
      // One that was connected has to give a code, or its passphrase.
      return OpenPanel(sync::DeviceJob(root).ready()
                           ? SetupPanel::Purpose::kConnect
                           : SetupPanel::Purpose::kStart);
    }
    if (!Save()) return;
    status_.clear();
    devices_ = std::make_shared<DevicesPanel>(workspace_.Root(), host_.wake);
    Add(devices_);
    back_ = Editing() ? Mode::kEditor : Mode::kList;
    mode_ = Mode::kDevices;
  }

  // Once the user is done with them.
  void CloseDevices() {
    if (!devices_->Closed()) return;
    const auto wish = devices_->Wanted();
    devices_->Detach();
    devices_.reset();
    mode_ = back_;
    using Wish = DevicesPanel::Wish;
    if (wish == Wish::kPhone) OpenPanel(SetupPanel::Purpose::kPhone);
    if (wish == Wish::kComputer) OpenPanel(SetupPanel::Purpose::kComputer);
    if (wish == Wish::kAlwaysOn) OpenPanel(SetupPanel::Purpose::kServer);
    if (wish == Wish::kLeft) {
      if (host_.request) host_.request();
      status_ = Tr(sync::kDeparted);
      Relist();
    }
    if (wish == Wish::kUpdate) OpenPanel(SetupPanel::Purpose::kUpdate);
    if (wish == Wish::kAway) OpenPanel(SetupPanel::Purpose::kAway);
  }

  // Asks once more, now that it is known what the folder has.
  void OpenFolder() {
    const auto path = TypedPath(name_text_);
    const auto notes = LookAtFolder(path);
    if (path != looked_at_) {
      looked_at_ = path;
      status_ = Tr("{0} there. ⏎ again uses it", Notes(notes));
      return;
    }
    if (!Save()) return;
    RememberNotesFolder(path);
    if (host_.open) host_.open(path);
  }

  bool ChooseWelcome(const Event& event) {
    if (!Welcomes()) return false;
    const std::string key = event.is_character() ? event.input() : "";
    const std::size_t last = std::size(kWelcome) - 1;
    if (event == Event::Return) {
      Welcome(welcome_);
    } else if (event == Event::ArrowUp || key == "k") {
      welcome_ -= welcome_ > 0 ? 1 : 0;
    } else if (event == Event::ArrowDown || key == "j") {
      welcome_ += welcome_ < last ? 1 : 0;
    } else {
      return false;
    }
    return true;
  }

  void Welcome(std::size_t choice) {
    if (choice == 1) return Devices();
    if (choice == 2) {
      looked_at_.clear();
      return AskName(Naming::kOpen);
    }
    ChangeSettings([](Settings& settings) {
      settings.started_fresh = true;
    });
    offers_setup_ = false;
  }

  Element WelcomeView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    Elements rows{
        text(""),
        hbox({text("Mandu'a") | bold | color(Colours().accent),
              text("  " + Tr("your second brain")) | color(Colours().muted)}),
        text(""),
        text(Tr("Your notes and tasks live with you")) | bold |
            color(Colours().accent),
        text(""),
        paragraph(Tr("There is no account, and nothing is sent to us. Notes "
                     "are ordinary files in a folder of this computer.")),
        text("")};
    int width = 0;
    for (const auto& choice : kWelcome) {
      width = std::max(width, string_width(Tr(choice.title)));
    }
    for (std::size_t i = 0; i < std::size(kWelcome); ++i) {
      auto title = text(std::string(i == welcome_ ? " › " : "   ") +
                        Tr(kWelcome[i].title)) |
                   size(WIDTH, EQUAL, width + 5);
      if (i == welcome_) title = title | bold | Picked() | reflect(cursor_box_);
      rows.push_back(hbox({std::move(title), text("  "),
                           paragraph(Tr(kWelcome[i].about)) |
                               color(Colours().muted) | flex}) |
                     reflect(welcome_boxes_[i]));
    }
    return hbox({text(" "), vbox(std::move(rows)) | flex, text(" ")});
  }

  void CopyPath() {
    if (!NoteOpen()) return;
    const auto path =
        HostPath(workspace_.Root(), PathFromUtf8(tab_->session.Id() + ".md"));
    if (host_.copy) host_.copy(path.string());
    status_ = Tr("Path copied");
  }

  // Sends the editor the key that stands for a command.
  void Press(const Event& key) {
    if (EditNote()) tab_->editor->OnEvent(key);
  }
  void Undo() { mode_ == Mode::kBoard ? UndoTask() : Press(Event::CtrlZ); }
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

  void OpenMenu() {
    // A question is left without an answer.
    if (mode_ == Mode::kName || mode_ == Mode::kDelete) mode_ = back_;
    back_ = Here();
    mode_ = Mode::kMenu;
    status_.clear();
    menus_ = BuildMenus();
    ShowMenu(0);
  }

  void ShowMenu(std::size_t which) {
    menu_ = which;
    menu_row_ = menu_top_ = 0;
  }

  // Goes around the ends, over the lines.
  void StepMenu(int step) {
    const auto& rows = menus_[menu_].rows;
    const auto count = rows.size();
    do {
      menu_row_ = (menu_row_ + (step > 0 ? 1 : count - 1)) % count;
    } while (rows[menu_row_] == nullptr);
  }

  void HandleMenu(const Event& event) {
    const std::string key = event.is_character() ? event.input() : "";
    const auto count = menus_.size();
    if (event == Event::ArrowRight || key == "l") {
      ShowMenu((menu_ + 1) % count);
    } else if (event == Event::ArrowLeft || key == "h") {
      ShowMenu((menu_ + count - 1) % count);
    } else if (event == Event::ArrowDown || key == "j") {
      StepMenu(1);
    } else if (event == Event::ArrowUp || key == "k") {
      StepMenu(-1);
    } else if (event == Event::Return) {
      RunMenu();
    } else if (event == Event::Escape || event == Event::F10 ||
               event == kMenuKey || key == "q") {
      mode_ = back_;
    }
  }

  void RunMenu() {
    const auto* command = menus_[menu_].rows[menu_row_];
    mode_ = back_;
    RunAction(ActionOf(command->id));
  }

  void PointMenu(const ftxui::Mouse& mouse) {
    using ftxui::Mouse;
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return StepMenu(mouse.button == Mouse::WheelDown ? 1 : -1);
    }
    const bool click =
        mouse.button == Mouse::Left && mouse.motion == Mouse::Pressed;
    if (menu_rows_.Contain(mouse.x, mouse.y)) {
      const auto row =
          menu_top_ + static_cast<std::size_t>(mouse.y - menu_rows_.y_min);
      const auto& rows = menus_[menu_].rows;
      if (row >= rows.size() || rows[row] == nullptr) return;
      // What is under the pointer is the one that a click runs.
      menu_row_ = row;
      if (click) RunMenu();
      return;
    }
    if (!click) return;
    for (std::size_t i = 0; i < menu_names_.size(); ++i) {
      if (menu_names_[i].Contain(mouse.x, mouse.y)) return ShowMenu(i);
    }
    if (!menu_box_.Contain(mouse.x, mouse.y)) mode_ = back_;
  }

  // Whether what a command turns on and off is on.
  bool IsOn(CommandId id) const {
    switch (id) {
      case CommandId::kPreview:
        return back_ == Mode::kList && Reading(*tab_);
      case CommandId::kSidePreview:
        return tab_->beside;
      case CommandId::kToggleSidebar:
        return settings_.sidebar_visible;
      case CommandId::kLivePreview:
        return settings_.live_preview;
      case CommandId::kVim:
        return settings_.vim_mode;
      case CommandId::kMouse:
        return settings_.mouse;
      case CommandId::kTheme:
        return settings_.light_theme;
      default:
        return false;
    }
  }

  // Takes the place of the first row while the menus are open.
  Element MenuNames() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    menu_names_.assign(menus_.size(), {0, -1, 0, -1});
    Elements names;
    for (std::size_t i = 0; i < menus_.size(); ++i) {
      auto name = text(" " + menus_[i].name + " ");
      if (i == menu_) name = name | bold | Picked();
      names.push_back(name | reflect(menu_names_[i]));
    }
    return hbox(std::move(names));
  }

  // The open menu, below its name.
  Element MenuView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto& rows = menus_[menu_].rows;
    std::vector<std::string> titles;
    int titles_width = 0;
    int keys_width = 0;
    for (const auto* command : rows) {
      std::string title;
      if (command != nullptr) {
        const bool on = command->ticked != nullptr && IsOn(command->id);
        title =
            (on ? " ✓ " : "   ") +
            Tr(command->ticked != nullptr ? command->ticked : command->title);
        keys_width =
            std::max(keys_width, string_width(ActionOf(command->id).keys));
      }
      titles_width = std::max(titles_width, string_width(title));
      titles.push_back(std::move(title));
    }
    const int width = titles_width + keys_width + 3;
    // Below the first row, with a frame of its own.
    const auto height = static_cast<std::size_t>(
        std::max(screen_box_.y_max - screen_box_.y_min - 3, 1));
    menu_top_ = std::min(menu_top_, menu_row_);
    if (menu_row_ >= menu_top_ + height) menu_top_ = menu_row_ - height + 1;
    Elements shown;
    for (std::size_t i = menu_top_;
         i < std::min(rows.size(), menu_top_ + height); ++i) {
      if (rows[i] == nullptr) {
        std::string line;
        for (int column = 0; column < width; ++column) line += "─";
        shown.push_back(text(line));
        continue;
      }
      auto row = hbox({text(Pad(titles[i], titles_width + 2)),
                       text(Pad(ActionOf(rows[i]->id).keys, keys_width + 1)) |
                           color(Colours().muted)});
      if (i == menu_row_)
        row = row | Picked() | bold | focusCursorBlockBlinking;
      shown.push_back(std::move(row));
    }
    auto box = vbox(std::move(shown)) | reflect(menu_rows_) | border |
               bgcolor(Colours().sidebar) | clear_under | reflect(menu_box_);
    int before = 0;
    for (std::size_t i = 0; i < menu_; ++i) {
      before += string_width(menus_[i].name) + 2;
    }
    const int columns = screen_box_.x_max - screen_box_.x_min + 1;
    before = std::clamp(before, 0, std::max(0, columns - width - 2));
    return vbox({emptyElement() | size(HEIGHT, EQUAL, 2),
                 hbox({emptyElement() | size(WIDTH, EQUAL, before),
                       std::move(box), filler()}),
                 filler()});
  }

  void ToggleTask() {
    if (EditNote()) tab_->editor->ToggleTask();
  }

  void TogglePreview() {
    if (!NoteOpen()) return;
    preview_ = Editing() || tab_->beside || !preview_;
    tab_->beside = false;
    tab_->scroll = 0;
    tab_->brought = {0, 0};
    FocusList();
  }

  // Between editing the note and reading it.
  void SwitchPreview() {
    if (!Editing() && Reading(*tab_)) return Edit();
    TogglePreview();
  }

  void SidePreview() {
    if (!NoteOpen()) return;
    tab_->beside = !tab_->beside;
    if (!tab_->beside) preview_ = false;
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
    if (!FollowAt(tab_->editor->Cursor()))
      status_ = Tr("No link at the cursor");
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
    status_ =
        Tr(settings_.*setting ? Mark("{0} on") : Mark("{0} off"), Tr(name));
  }
  void ToggleVim() { ToggleSetting(&Settings::vim_mode, Mark("Vim mode")); }
  void ToggleLive() {
    ToggleSetting(&Settings::live_preview, Mark("Live preview"));
  }

  void ToggleTheme() {
    ChangeSettings([](Settings& settings) {
      mandua::ToggleTheme(settings);
    });
    status_ = Tr(settings_.light_theme ? Mark("{0} on") : Mark("{0} off"),
                 Tr("Light theme"));
  }
  void ToggleSidebar() {
    ToggleSetting(&Settings::sidebar_visible, Mark("List beside the editor"));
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
    for (auto* tab : AllTabs()) tab->editor->Configure(settings_);
    if (host_.mouse && settings_.mouse != mouse) host_.mouse(settings_.mouse);
    if (host_.auto_sync && settings_.auto_sync != auto_sync) {
      host_.auto_sync(settings_.auto_sync);
    }
  }

  void OpenSettings() {
    back_ = Here();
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
      if (option_ < kSetupRow) ++option_;
    } else if (event == Event::ArrowRight || event == Event::Return ||
               event == Event::Character(' ')) {
      ChangeOption(1);
    } else if (event == Event::ArrowLeft) {
      ChangeOption(-1);
    } else if (option_ == kTrashRow && event.is_character() &&
               event.input().size() == 1 && event.input()[0] >= '0' &&
               event.input()[0] <= '9') {
      return TypeTrashDays(event.input()[0]);
    }
    typed_days_ = 0;
  }

  // Any number of days, by its digits.
  void TypeTrashDays(char digit) {
    typed_days_ = typed_days_ * 10 + (digit - '0');
    if (typed_days_ > kMostTrashDays) typed_days_ = digit - '0';
    if (typed_days_ >= kFewestTrashDays) KeepTrash(typed_days_);
  }

  void KeepTrash(std::optional<int> days) {
    try {
      workspace_.SetTrashDays(days);
      // Marks what is already older, so that it can be told.
      workspace_.CheckTrash();
      status_ = workspace_.TrashNotice();
    } catch (const std::exception& error) {
      status_ = error.what();
    }
  }

  // The usual period after the present one, or before it.
  void StepTrashDays(int step) {
    const auto usual = UsualTrashDays();
    const int now = workspace_.TrashDays().value_or(0);
    const auto days = [](const std::optional<int>& one) {
      return one.value_or(0);
    };
    if (step > 0) {
      const auto next =
          std::find_if(usual.begin(), usual.end(), [&](const auto& one) {
            return days(one) > now;
          });
      return KeepTrash(next == usual.end() ? usual.front() : *next);
    }
    const auto last =
        std::find_if(usual.rbegin(), usual.rend(), [&](const auto& one) {
          return days(one) < now;
        });
    KeepTrash(last == usual.rend() ? usual.back() : *last);
  }

  void ChangeOption(int step) {
    if (option_ == kSetupRow) {
      mode_ = back_;
      return Devices();
    }
    if (option_ == kTrashRow) return StepTrashDays(step);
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
      if (row > kSetupRow) return;
      option_ = row;
      // Where it says that there is more, which is seen then.
      if (row >= offers_end_) return;
      return ChangeOption(1);
    }
    if (!palette_box_.Contain(mouse.x, mouse.y)) mode_ = back_;
  }

  Element SettingsView() {
    std::vector<Offer> rows;
    for (const auto& option : kOptions) {
      rows.push_back({Offer::Kind::kCommand, "", Tr(option.name),
                      "‹ " + option.value(settings_) + " ›"});
    }
    rows.push_back({Offer::Kind::kCommand, "", Tr("Erase from the trash"),
                    "‹ " + TrashDaysName(workspace_.TrashDays()) + " ›"});
    rows.push_back(
        {Offer::Kind::kCommand, "", Tr("Connected devices"), Tr("open…")});
    return Overlay(ftxui::text(Tr("Settings")) | ftxui::bold, std::move(rows),
                   option_);
  }

  void ToggleMouse() {
    ToggleSetting(&Settings::mouse, Mark("Mouse"));
    if (!settings_.mouse) status_ = Tr("Mouse off: the terminal has it");
  }

  void About() {
    if (!Save()) return;
    if (Editing()) Leave();
    mode_ = Mode::kAbout;
  }

  void ShowDiagrams() { ShowFigures(false, 0); }

  // Shows whole what may not fit, beginning with a diagram or a table.
  void ShowFigures(bool table, std::size_t index) {
    if (!NoteOpen() || !Save()) return;
    const auto& box = tab_->view_box;
    const int columns =
        Reading(*tab_) ? box.x_max - box.x_min + 1 : tab_->editor->Room();
    figures_ = FiguresIn(markdown::Parse(Printable(tab_->editor->Text())),
                         columns, table ? std::optional(index) : std::nullopt);
    if (figures_.empty()) {
      status_ = Tr("This note has no diagrams or wide tables");
      return;
    }
    const auto found = std::find_if(
        figures_.begin(), figures_.end(), [&](const WholeFigure& one) {
          return one.table.has_value() == table && one.index == index;
        });
    if (Editing()) Leave();
    ShowDiagram(found == figures_.end()
                    ? 0
                    : static_cast<std::size_t>(found - figures_.begin()));
  }

  // Shows one of the note by what it says.
  void ShowDiagram(const std::string& source) {
    const auto body = [](const std::string& text) {
      return text.substr(0, text.find_last_not_of('\n') + 1);
    };
    const auto all =
        markdown::DiagramsIn(markdown::Parse(Printable(tab_->editor->Text())));
    const auto found =
        std::find_if(all.begin(), all.end(), [&](const std::string& one) {
          return body(one) == body(source);
        });
    ShowFigures(false, static_cast<std::size_t>(found - all.begin()));
  }

  void ShowDiagram(std::size_t which) {
    diagram_ = which;
    diagram_x_ = diagram_y_ = 0;
    mode_ = Mode::kDiagram;
  }

  void HandleDiagram(const Event& event) {
    const std::string key = event.is_character() ? event.input() : "";
    const int page = std::max(1, diagram_rows_ - 1);
    if (event == Event::ArrowLeft || key == "h") {
      diagram_x_ -= 4;
    } else if (event == Event::ArrowRight || key == "l") {
      diagram_x_ += 4;
    } else if (event == Event::ArrowUp || key == "k") {
      --diagram_y_;
    } else if (event == Event::ArrowDown || key == "j") {
      ++diagram_y_;
    } else if (event == Event::PageUp || event == Event::PageDown) {
      diagram_y_ += event == Event::PageDown ? page : -page;
    } else if (event == Event::Home) {
      diagram_x_ = diagram_y_ = 0;
    } else if (event == Event::Tab) {
      ShowDiagram((diagram_ + 1) % figures_.size());
    } else if (event == Event::TabReverse) {
      ShowDiagram((diagram_ + figures_.size() - 1) % figures_.size());
    } else if (event == Event::Escape || key == "q" || key == "z") {
      mode_ = Mode::kList;
    }
  }

  // The part of the diagram that fits, which the arrows move over it.
  Element DiagramView(const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto& figure = figures_[diagram_];
    diagram_rows_ = box.y_max - box.y_min + 1;
    const int columns = box.x_max - box.x_min + 1;
    const auto keep_inside = [&](int wide, int tall) {
      diagram_x_ = std::clamp(diagram_x_, 0, std::max(0, wide - columns));
      diagram_y_ = std::clamp(diagram_y_, 0, std::max(0, tall - diagram_rows_));
    };
    if (figure.table) {
      const auto table = DrawTable(*figure.table, 0);
      keep_inside(table.columns, static_cast<int>(table.lines.size()));
      return TableLines(table, diagram_x_, diagram_y_);
    }
    const auto drawing = diagrams_.Text(figure.diagram, 0);
    if (!drawing->problem.empty()) {
      return text(drawing->problem) | color(Colours().muted) | center;
    }
    const int rows = static_cast<int>(
        std::count(drawing->content.begin(), drawing->content.end(), '\n'));
    keep_inside(drawing->columns, rows + 1);
    return DiagramLines(drawing->content, diagram_x_, diagram_y_);
  }

  static Element AboutView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const BuildInfo build = AboutBuild();
    std::string libraries;
    for (const auto& library : BundledLibraries()) {
      if (!libraries.empty()) libraries += ", ";
      libraries += library.name + " " + library.version;
    }
    const auto fact = [](const std::string& name, const std::string& value) {
      const auto used = std::min<std::size_t>(CountCharacters(name), 11);
      return text(name + std::string(12 - used, ' ') + value);
    };
    const auto made = MadeInParaguay();
    const auto at = made.find(kHeart);
    const auto after = at + std::string_view(kHeart).size();
    return vbox(
        {text("Mandu'a " + build.version) | bold | color(Colours().accent),
         hbox({text(made.substr(0, at)),
               text(kHeart) |
                   color(UsedPalette() == Palette::kTheme
                             ? ftxui::Color::RGB(kHeartColour >> 16,
                                                 kHeartColour >> 8 & 0xFF,
                                                 kHeartColour & 0xFF)
                             : Colours().warning),
               text(made.substr(after))}) |
             ftxui::hyperlink(kProjectAddress),
         text(""), fact(Tr("Author"), kAuthor),
         fact(Tr("Commit"), build.commit), fact(Tr("Build"), build.type),
         fact(Tr("Compiler"), build.compiler), text(""),
         text(Tr("Libraries")) | bold, paragraph(libraries)});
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
        {"Alt+N", &Tui::NewTask, CommandId::kNewTask, 'a'},
        {"", &Tui::NewList, CommandId::kNewList, 0},
        {"Ctrl+S", &Tui::SaveNote, CommandId::kSave, 0},
        {"F2", &Tui::Rename, CommandId::kRename, 'r'},
        {"M", &Tui::AskFolder, CommandId::kMoveToFolder, 'M'},
        {"c", &Tui::Duplicate, CommandId::kDuplicate, 'c'},
        {"x", &Tui::OtherVersion, CommandId::kOtherVersion, 'x'},
        {"X", &Tui::AskKeep, CommandId::kKeepVersion, 'X'},
        {"d", &Tui::AskTrash, CommandId::kTrash, 'd'},
        {"u", &Tui::RestoreTrashed, CommandId::kRestore, 'u'},
        {"Alt+Del", &Tui::ShowTrash, CommandId::kTrashView, 'D'},
        {"s", &Tui::SyncNow, CommandId::kSync, 's'},
        {"", &Tui::Devices, CommandId::kDevices, 0},
        {"Ctrl+W", &Tui::CloseCurrent, CommandId::kCloseTab, 'w'},
        {"", &Tui::CloseOthers, CommandId::kCloseOthers, 0},
        {"", &Tui::CloseRight, CommandId::kCloseRight, 0},
        {"", &Tui::CloseAll, CommandId::kCloseAll, 0},
        {"t", &Tui::Reopen, CommandId::kReopen, 't'},
        {"Ctrl+PgDn", &Tui::NextTab, CommandId::kNextTab, 0},
        {"Ctrl+PgUp", &Tui::PreviousTab, CommandId::kPreviousTab, 0},
        {"Alt+Shift+→", &Tui::MoveTabRight, CommandId::kMoveTabRight, 0},
        {"Alt+Shift+←", &Tui::MoveTabLeft, CommandId::kMoveTabLeft, 0},
        {"Ctrl+\\", &Tui::SplitRight, CommandId::kSplitRight, 0},
        {"", &Tui::SplitDown, CommandId::kSplitDown, 0},
        {"F6", &Tui::NextPane, CommandId::kNextPane, 0},
        {"Alt+V", &Tui::SidePreview, CommandId::kSidePreview, 'v'},
        {"z", &Tui::ShowDiagrams, CommandId::kDiagrams, 'z'},
        {"", &Tui::InsertFile, CommandId::kInsertFile, 0},
        {"", &Tui::AskExport, CommandId::kExportPdf, 0},
        {"", &Tui::AskSaveCopy, CommandId::kSaveCopy, 0},
        {"", &Tui::AskBringBack, CommandId::kBringBackCopy, 0},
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
        {"Alt+H", &Tui::StartReplace, CommandId::kReplace, 0},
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
        {"Tab", &Tui::Format<Format::kIndent>, CommandId::kIndent, 0},
        {"Shift+Tab", &Tui::Format<Format::kOutdent>, CommandId::kOutdent, 0},
        {"Ctrl+E", &Tui::SetDate, CommandId::kSetDate, 0},
        {"", &Tui::AskList, CommandId::kFileTask, 0},
        {"Del", &Tui::DeleteTask, CommandId::kDeleteTask, 0},
        {"Ctrl+T q", &Tui::Format<Format::kQuote>, CommandId::kQuote, 0},
        {"Ctrl+T t", &Tui::Table, CommandId::kTable, 0},
        {"Ctrl+T x", &Tui::ToggleTask, CommandId::kToggleTask, 0},
        {"F1", &Tui::CommandPalette, CommandId::kPalette, '>'},
        {"Alt+P", &Tui::TogglePreview, CommandId::kPreview, 'p'},
        {"Esc", &Tui::FocusList, CommandId::kFocusSidebar, 0},
        {"", &Tui::CollapseAll, CommandId::kCollapseAll, 0},
        {"o", &Tui::SortNotes, CommandId::kSortNotes, 'o'},
        {"l", &Tui::Links, CommandId::kBacklinks, 'l'},
        {"", &Tui::ToggleLive, CommandId::kLivePreview, 0},
        {"", &Tui::ToggleVim, CommandId::kVim, 0},
        {"m", &Tui::ToggleMouse, CommandId::kMouse, 'm'},
        {"Ctrl+P", &Tui::QuickOpen, CommandId::kQuickOpen, 0},
        {"Alt+Home", &Tui::Home, CommandId::kHome, 0},
        {"", &Tui::ToNotes, CommandId::kNotes, 0},
        {"Ctrl+G", &Tui::Tasks, CommandId::kTaskLists, 'g'},
        {"F12", &Tui::FollowLink, CommandId::kFollowLink, 0},
        {"Alt+←", &Tui::Back, CommandId::kBack, 0},
        {"Alt+→", &Tui::Forward, CommandId::kForward, 0},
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
        App::kTerminal));
    return table;
  }

  static const Action& ActionOf(CommandId id) {
    const auto actions = Actions();
    return *std::find_if(actions.begin(), actions.end(),
                         [id](const Action& action) {
                           return action.id == id;
                         });
  }

  // Runs a command chosen by name. Most are about notes, not what is due.
  void RunAction(const Action& action) {
    constexpr CommandId here[] = {
        CommandId::kUndo,       CommandId::kSetDate,  CommandId::kFileTask,
        CommandId::kDeleteTask, CommandId::kHome,     CommandId::kTaskLists,
        CommandId::kNewTask,    CommandId::kNewList,  CommandId::kSettings,
        CommandId::kNotes,      CommandId::kRename,   CommandId::kDuplicate,
        CommandId::kTrash,      CommandId::kExportPdf};
    if (mode_ == Mode::kBoard && std::find(std::begin(here), std::end(here),
                                           action.id) == std::end(here)) {
      mode_ = Mode::kList;
    }
    (this->*action.run)();
  }

  // The date of a task --------------------------------------------------------

  void Table() {
    if (EditNote()) EditTable(tab_->editor->Cursor());
  }

  // Opens the form of the table there, or of a new one.
  void EditTable(std::size_t at) {
    if (tab_->session.ReadOnly()) return;
    tab_->editor->FinishDate();
    if (!Save()) return;
    status_.clear();
    table_ = std::make_shared<TablePanel>(
        TableForm::Open(tab_->editor->Text(), at).value_or(TableForm()));
    Add(table_);
    mode_ = Mode::kTable;
  }

  // Once the user is done with it.
  void CloseTable() {
    if (!table_->Closed()) return;
    const auto table = std::exchange(table_, nullptr);
    table->Detach();
    mode_ = Mode::kEditor;
    if (!table->Saves()) return;
    const auto saved =
        table->Form().Save(tab_->editor->Text(), tab_->editor->Cursor());
    if (!saved) return;
    tab_->editor->ChangeTable(saved->edit);
    status_ = TableForm::Notice(saved->place);
  }

  void SetDate() {
    std::optional<Due> before;
    if (mode_ == Mode::kBoard) {
      const auto* row = CurrentTask();
      if (row == nullptr) return;
      before = row->task.task.due;
      back_ = Mode::kBoard;
    } else {
      if (!EditNote() || tab_->session.ReadOnly()) return;
      tab_->editor->FinishDate();
      before = tab_->editor->DueHere();
      back_ = Mode::kEditor;
    }
    picker_.emplace(Now(), before);
    when_text_.clear();
    hour_text_ = picker_->Time();
    line_cursor_ = 0;
    status_.clear();
    mode_ = Mode::kDate;
  }

  bool HasCalendar() const {
    return screen_box_.x_max - screen_box_.x_min + 1 >= kCalendarWidth;
  }

  void GoToPart(DatePicker::Part part) {
    picker_->GoTo(part);
    line_cursor_ =
        static_cast<int>(part == DatePicker::Part::kTime ? hour_text_.size()
                                                         : when_text_.size());
  }

  void HandleDate(Event event) {
    using Part = DatePicker::Part;
    const Part part = picker_->Where();
    const bool calendar = part == Part::kCalendar;
    if (part == Part::kRemind && picker_->Adding() && HandleAdding(event)) {
      return;
    }
    if (event == Event::Escape || event == Event::CtrlE) {
      mode_ = back_;
    } else if (event == Event::Return) {
      AcceptDate();
    } else if (event == Event::Tab || event == Event::TabReverse) {
      const int step = event == Event::Tab ? 1 : 3;
      Part next = part;
      do {
        next = static_cast<Part>((static_cast<int>(next) + step) % 4);
      } while ((next == Part::kCalendar && !HasCalendar()) ||
               (next == Part::kRemind && picker_->Reminders().empty()));
      GoToPart(next);
    } else if (event == Event::PageUp || event == Event::PageDown) {
      picker_->MoveMonth(event == Event::PageUp ? -1 : 1);
    } else if (event == Event::ArrowUp || event == Event::ArrowDown) {
      const int step = event == Event::ArrowUp ? -1 : 1;
      if (calendar) picker_->MoveDay(7 * step);
      if (part == Part::kList) picker_->Step(step);
      if (part == Part::kTime) {
        picker_->StepTime(step);
        ShowTime();
      }
      if (part == Part::kRemind) picker_->StepRemind(step);
    } else if (calendar) {
      if (event == Event::ArrowLeft) picker_->MoveDay(-1);
      if (event == Event::ArrowRight) picker_->MoveDay(1);
    } else if (part == Part::kRemind) {
      if (event == Event::ArrowLeft) picker_->StepRemind(-1);
      if (event == Event::ArrowRight) picker_->StepRemind(1);
      if (event == Event::Character(' ')) {
        ToggleRemind(picker_->RemindAt());
      }
    } else if (part == Part::kTime) {
      hour_->OnEvent(std::move(event));
      picker_->SetTime(hour_text_);
    } else if (event == Event::Delete && when_text_.empty()) {
      FinishForm({});
    } else {
      const std::string before = when_text_;
      when_->OnEvent(std::move(event));
      if (when_text_ != before) picker_->SetQuery(when_text_);
    }
  }

  void ToggleRemind(std::size_t index) {
    picker_->ToggleRemind(index);
    count_fresh_ = true;
  }

  // A key for the reminder that is being added.
  bool HandleAdding(const Event& event) {
    if (event == Event::Escape) {
      picker_->StopAdding();
    } else if (event == Event::Return) {
      picker_->Add();
    } else if (event == Event::ArrowUp || event == Event::ArrowDown) {
      picker_->StepCount(event == Event::ArrowUp ? 1 : -1);
      count_fresh_ = true;
    } else if (event == Event::ArrowLeft || event == Event::ArrowRight) {
      picker_->StepUnit(event == Event::ArrowLeft ? -1 : 1);
    } else if (event == Event::Backspace) {
      std::string count = picker_->Adding()->count;
      if (!count.empty()) count.pop_back();
      picker_->SetCount(count);
      count_fresh_ = false;
    } else if (event.is_character()) {
      const std::string digit = event.character();
      if (digit.size() != 1 || digit[0] < '0' || digit[0] > '9') return true;
      // The first one takes the place of what was offered.
      const std::string count = count_fresh_ ? "" : picker_->Adding()->count;
      if (count.size() < 3) picker_->SetCount(count + digit);
      count_fresh_ = false;
    } else {
      return false;
    }
    return true;
  }

  void ShowTime() {
    hour_text_ = picker_->Time();
    if (picker_->Where() == DatePicker::Part::kTime) {
      line_cursor_ = static_cast<int>(hour_text_.size());
    }
  }

  void AcceptDate() {
    if (picker_->Adding() && !picker_->Add()) {
      return GoToPart(DatePicker::Part::kRemind);
    }
    if (const auto answer = picker_->Answer()) return FinishForm(*answer);
    if (!picker_->TimeIsValid()) GoToPart(DatePicker::Part::kTime);
  }

  void FinishForm(DateAnswer answer) {
    mode_ = back_;
    if (mode_ != Mode::kBoard) return tab_->editor->SetDate(answer.due);
    EditBoard([&] {
      return board_.Move(board_at_, answer.due, Now());
    });
    if (!status_.empty()) return;
    const auto where = board_.Whereabouts(Now());
    if (!where.empty()) status_ = Tr("Moved to {0}", where);
  }

  // Whether a click is the second one at the same place.
  bool Twice(const ftxui::Mouse& mouse) {
    const auto now = std::chrono::steady_clock::now();
    const bool twice = now - clicked_ < kDoubleClick && clicked_x_ == mouse.x &&
                       clicked_y_ == mouse.y;
    // A third click starts again.
    clicked_ = twice ? std::chrono::steady_clock::time_point() : now;
    clicked_x_ = mouse.x;
    clicked_y_ = mouse.y;
    return twice;
  }

  void PointDate(const ftxui::Mouse& mouse) {
    using ftxui::Mouse;
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return picker_->MoveMonth(mouse.button == Mouse::WheelUp ? -1 : 1);
    }
    if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
    const auto in = [&mouse](const ftxui::Box& box) {
      return box.Contain(mouse.x, mouse.y);
    };
    if (!in(date_box_)) {
      mode_ = back_;
      return;
    }
    for (std::size_t i = 0; i < choice_boxes_.size(); ++i) {
      if (!in(choice_boxes_[i])) continue;
      picker_->Select(i);
      return AcceptDate();
    }
    if (in(set_box_)) return AcceptDate();
    for (std::size_t i = 0; i < kUsualTimes.size(); ++i) {
      if (!in(time_boxes_[i])) continue;
      picker_->ToggleTime(kUsualTimes[i]);
      return ShowTime();
    }
    for (std::size_t i = 0; i < remind_boxes_.size(); ++i) {
      if (!in(remind_boxes_[i])) continue;
      picker_->GoTo(DatePicker::Part::kRemind);
      return ToggleRemind(i);
    }
    if (picker_->Adding()) {
      const auto units = picker_->Units();
      for (std::size_t i = 0; i < units.size(); ++i) {
        if (!in(unit_boxes_[i])) continue;
        picker_->GoTo(DatePicker::Part::kRemind);
        return picker_->SetUnit(units[i]);
      }
      if (in(count_box_)) return picker_->GoTo(DatePicker::Part::kRemind);
      if (in(add_box_)) {
        picker_->GoTo(DatePicker::Part::kRemind);
        picker_->Add();
        return;
      }
    }
    if (in(hour_box_)) return GoToPart(DatePicker::Part::kTime);
    if (!HasCalendar()) return;
    if (in(month_boxes_[0])) return picker_->MoveMonth(-1);
    if (in(month_boxes_[1])) return picker_->MoveMonth(1);
    const auto page = CalendarPage(picker_->Month());
    for (std::size_t i = 0; i < page.size(); ++i) {
      if (!in(day_boxes_[i])) continue;
      // An hour may follow, so the first click only chooses it.
      picker_->Pick(page[i]);
      if (Twice(mouse)) AcceptDate();
      return;
    }
  }

  Element DateView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    using Part = DatePicker::Part;
    const auto& choices = picker_->Choices();
    choice_boxes_.assign(choices.size(), {0, -1, 0, -1});
    Elements list;
    for (std::size_t i = 0; i < choices.size(); ++i) {
      auto row = hbox({text(" " + choices[i].label), filler(),
                       text(choices[i].detail + " ")});
      const bool on = i == picker_->Selected() && picker_->Listed();
      row = on ? row | Picked() | bold | focusCursorBlockBlinking : row;
      list.push_back(row | reflect(choice_boxes_[i]));
    }
    if (list.empty()) {
      list.push_back(text(" " + Tr("No such date")) | color(Colours().muted));
    }
    Element middle = vbox(std::move(list)) | flex;
    if (HasCalendar()) {
      middle = hbox({std::move(middle), separator(), CalendarView()});
    }
    const auto field = [this](const Component& of, Part part) {
      return picker_->Where() == part ? Field(of) : of->Render();
    };
    Element time = field(hour_, Part::kTime);
    if (hour_text_.empty() && picker_->Where() != Part::kTime) {
      time = text(Tr("none")) | color(Colours().muted);
    } else if (!picker_->TimeIsValid()) {
      time = time | color(Colours().warning);
    }
    Element query = field(when_, Part::kList);
    if (when_text_.empty() && picker_->Where() != Part::kList) query = text("");
    auto hint = text(" " + Tr("fri 9pm, in 3 days, 14 jan") + " ") |
                color(Colours().muted);
    auto box =
        vbox({hbox({text(" "), std::move(query) | flex, std::move(hint)}),
              separator(), std::move(middle) | size(HEIGHT, EQUAL, 8),
              separator(),
              hbox({hbox({text(" " + Tr("Time") + "  "),
                          std::move(time) | flex}) |
                        reflect(hour_box_) | flex,
                    TimesView()}),
              RemindView(), separator(),
              hbox({text(" "),
                    // With a reminder it may need two lines.
                    paragraph(picker_->Summary()) | bold |
                        color(picker_->Answer() ? Colours().bright
                                                : Colours().warning) |
                        flex,
                    text(" " + SetTitle() + " ") | Picked() | bold |
                        reflect(set_box_),
                    text(" ")})}) |
        border |
        size(WIDTH, EQUAL, HasCalendar() ? kCalendarWidth - 4 : kDateWidth) |
        bgcolor(Colours().sidebar) | clear_under | reflect(date_box_);
    return vbox({text(""), hbox({filler(), std::move(box), filler()})});
  }

  static std::string SetTitle() {
    std::string title = Tr(CommandTitle(CommandId::kSetDate));
    return title.substr(0, title.find("..."));
  }

  Element TimesView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto chosen = picker_->ChosenTime();
    Elements times;
    for (std::size_t i = 0; i < kUsualTimes.size(); ++i) {
      auto time = text(WriteTime(kUsualTimes[i]));
      time = chosen == kUsualTimes[i] ? time | inverted
                                      : time | color(Colours().accent);
      times.push_back(time | reflect(time_boxes_[i]));
      times.push_back(text(" "));
    }
    return hbox(std::move(times));
  }

  Element RemindView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto choices = picker_->Reminders();
    remind_boxes_.assign(choices.empty() ? 0 : choices.size() + 1,
                         {0, -1, 0, -1});
    const bool here = picker_->Where() == DatePicker::Part::kRemind;
    auto label = text(" " + Tr("Remind") + "  ");
    if (choices.empty()) label = label | color(Colours().muted);
    if (here) label = label | bold | color(Colours().bright);
    Elements row;
    for (std::size_t i = 0; i < remind_boxes_.size(); ++i) {
      const bool adds = i == choices.size();
      auto choice = text(adds ? Tr("Add...") : choices[i].label);
      const bool on = adds ? picker_->Adding().has_value() : choices[i].chosen;
      choice = on ? choice | inverted : choice | color(Colours().accent);
      // The keyboard is at one, which Space chooses.
      if (here && i == picker_->RemindAt()) choice = choice | bold | underlined;
      row.push_back(hbox({choice | reflect(remind_boxes_[i]), text(" ")}));
    }
    auto line = hbox({std::move(label), hflow(std::move(row)) | flex});
    if (!picker_->Adding()) return line;
    return vbox({std::move(line), AddingView(here)});
  }

  // How many of what, for a reminder of any length.
  Element AddingView(bool here) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto adding = *picker_->Adding();
    auto count =
        text(" " + adding.count + " ") | size(WIDTH, GREATER_THAN, 4) |
        (UsedPalette() == Palette::kTheme ? bgcolor(Colours().selection)
                                          : underlined);
    if (here) count = count | bold | color(Colours().bright);
    Elements row = {
        hbox({text(" "), std::move(count) | reflect(count_box_), text(" ")})};
    const auto units = picker_->Units();
    for (std::size_t i = 0; i < units.size(); ++i) {
      auto unit = text(UnitName(units[i]));
      unit = units[i] == picker_->Unit() ? unit | inverted
                                         : unit | color(Colours().accent);
      row.push_back(hbox({unit | reflect(unit_boxes_[i]), text(" ")}));
    }
    row.push_back(text(picker_->AddingHint() + " ") | color(Colours().muted));
    row.push_back(text(" " + Tr("Add") + " ") | Picked() | reflect(add_box_));
    return hflow(std::move(row));
  }

  Element CalendarView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const Day month = picker_->Month();
    Elements weeks;
    weeks.push_back(hbox(
        {text(" < ") | color(Colours().accent) | reflect(month_boxes_[0]),
         text(MonthName(month)) | hcenter | flex,
         text(" > ") | color(Colours().accent) | reflect(month_boxes_[1])}));
    Elements names;
    for (int i = 0; i < 7; ++i) {
      names.push_back(text(" " + WeekdayLetters(i)));
    }
    names.push_back(text(" "));
    weeks.push_back(hbox(std::move(names)) | color(Colours().muted));
    const auto page = CalendarPage(month);
    const auto chosen = picker_->Chosen();
    for (std::size_t week = 0; week < page.size() / 7; ++week) {
      Elements days;
      for (std::size_t i = week * 7; i < week * 7 + 7; ++i) {
        const Day day = page[i];
        const auto number = std::to_string(static_cast<unsigned>(day.day()));
        auto cell = text(number.size() < 2 ? " " + number : number);
        if (day == picker_->Today()) {
          cell = cell | bold | color(Colours().accent) | underlined;
        } else if (day.month() != month.month()) {
          cell = cell | color(Colours().muted);
        }
        if (chosen == day) cell = cell | inverted;
        days.push_back(text(" "));
        days.push_back(cell | reflect(day_boxes_[i]));
      }
      days.push_back(text(" "));
      weeks.push_back(hbox(std::move(days)));
    }
    return vbox(std::move(weeks)) | size(WIDTH, EQUAL, 22);
  }

  // What is due --------------------------------------------------------------

  void Tasks() {
    mode_ == Mode::kBoard && !HomeShown() ? LeaveBoard() : ShowTasks({});
  }
  void Home() { ShowTasks({TaskScope::Kind::kHome}); }
  void ToNotes() {
    if (mode_ == Mode::kBoard) LeaveBoard();
  }

  // By the order of the names in the first row.
  void GoTo(std::size_t place) {
    if (place == 0) return Home();
    if (place == 1) return BoardShown() ? LeaveBoard() : FocusList();
    if (!BoardShown() || HomeShown()) ShowTasks({});
  }

  void ShowTasks(const TaskScope& scope) {
    if (!CloseTask()) return;
    if (!tab_->session.Id().empty()) tab_->editor->FinishDate();
    if (!Save()) return;
    tab_->editor->SetEditing(false);
    status_.clear();
    workspace_.InvalidateIndex();
    mode_ = Mode::kBoard;
    day_ = Now().day;
    board_.Show(scope, Now());
    board_at_ = board_top_ = 0;
    if (!Actionable(board_at_)) StepBoard(1);
  }

  void LeaveBoard() {
    if (!CloseTask()) return;
    mode_ = Mode::kList;
    status_.clear();
    board_.Show({}, Now());
    Reload();
  }

  void StepEntry(int step) {
    const auto& entries = board_.Entries();
    const auto now = std::find_if(entries.begin(), entries.end(),
                                  [this](const TaskEntry& one) {
                                    return one.scope == board_.Scope();
                                  }) -
                     entries.begin();
    const auto next = now + step;
    if (next < 0 || next >= std::ssize(entries)) return;
    ShowTasks(TaskScope(entries[static_cast<std::size_t>(next)].scope));
  }

  void ClickEntry(const ftxui::Mouse& mouse) {
    const auto row = static_cast<std::size_t>(mouse.y - entries_box_.y_min);
    if (row >= entry_rows_.size() || !entry_rows_[row]) return;
    ShowTasks(TaskScope(board_.Entries()[*entry_rows_[row]].scope));
  }

  // What the sidebar has while tasks are shown.
  Element EntriesView(const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    entries_box_ = box;
    const int columns = box.x_max - box.x_min + 1;
    std::vector<std::pair<std::string, std::optional<std::size_t>>> rows;
    const auto& entries = board_.Entries();
    std::size_t chosen = 0;
    // The ones that are always there, then lists, then notes.
    constexpr std::size_t fixed = 3;
    bool notes = false;
    for (std::size_t i = 0; i < entries.size(); ++i) {
      const auto& entry = entries[i];
      const bool list = i < fixed || IsTaskList(entry.scope.id);
      if ((i == fixed && list) || (!list && !std::exchange(notes, true))) {
        rows.emplace_back("", std::nullopt);
        rows.emplace_back(list ? Tr("Lists") : Tr("In notes"), std::nullopt);
      }
      if (entry.scope == board_.Scope()) chosen = rows.size();
      rows.emplace_back(entry.name, i);
    }
    const auto height =
        static_cast<std::size_t>(std::max(box.y_max - box.y_min + 1, 1));
    const std::size_t top = chosen >= height ? chosen - height + 1 : 0;
    entry_rows_.clear();
    Elements shown;
    for (std::size_t i = top; i < std::min(rows.size(), top + height); ++i) {
      const auto& [name, index] = rows[i];
      entry_rows_.push_back(index);
      if (!index) {
        shown.push_back(text(" " + name) | color(Colours().muted));
        continue;
      }
      const auto count = entries[*index].count;
      const std::string number = count > 0 ? std::to_string(count) : "";
      auto row = hbox({text("  " + Shorten(Printable(name),
                                           columns - 4 - string_width(number))),
                       filler(), text(number + " ") | color(Colours().muted)});
      if (i == chosen) row = row | bold | Picked() | reflect(cursor_box_);
      shown.push_back(std::move(row));
    }
    return vbox(std::move(shown));
  }

  void NewTask() {
    if (mode_ != Mode::kBoard && mode_ != Mode::kList) FocusList();
    AskName(Naming::kTask);
  }
  void NewList() { AskName(Naming::kList); }

  void AddTask() {
    const bool shown = back_ == Mode::kBoard;
    mode_ = back_;
    std::string id;
    EditBoard([&] {
      id = shown ? board_.Add(name_text_, Now())
                 : board_.AddToInbox(name_text_, Now());
      return true;
    });
    if (!id.empty() && status_.empty()) {
      const auto where = board_.Whereabouts(Now());
      status_ = Tr("Added to {0}", where.empty() ? TaskListName(id) : where);
    }
  }

  void RenameList() {
    Relocate(target_, std::string(kInbox) + "/" + name_text_);
    const std::string now = std::string(kInbox) + "/" + name_text_;
    if (workspace_.Read(now)) ShowTasks({TaskScope::Kind::kNote, now});
  }

  void DeleteTask() {
    if (mode_ != Mode::kBoard || CurrentTask() == nullptr) {
      status_ = Tr("Choose a task first");
      return;
    }
    const std::size_t at = board_at_;
    const std::string title = board_.Rows()[at].title;
    EditBoard([&] {
      return board_.Delete(at, Now());
    });
    SettleBoard(at);
    if (status_.empty()) {
      status_ = Tr("Deleted {0}. Ctrl+Z brings it back", Printable(title));
    }
  }

  // Selects what took the place of a row that went away.
  void SettleBoard(std::size_t at) {
    board_at_ = std::min(at, board_.Rows().size() - 1);
    if (!Actionable(board_at_)) StepBoard(-1);
    if (!Actionable(board_at_)) StepBoard(1);
  }

  // Asks which list the selected task goes to.
  void AskList() {
    if (mode_ != Mode::kBoard || CurrentTask() == nullptr) {
      status_ = Tr("Choose a task first");
      return;
    }
    if (!board_.CanFile(board_at_)) {
      status_ = Tr("It is in a note, and stays there");
      return;
    }
    back_ = Mode::kBoard;
    mode_ = Mode::kLists;
    status_.clear();
    wanted_.clear();
    line_cursor_ = 0;
    FillPalette();
  }

  void FillLists() {
    offers_.clear();
    offered_ = 0;
    std::vector<std::string> names;
    std::map<std::string, std::string> ids;
    for (const auto& entry : board_.Entries()) {
      if (!IsTaskList(entry.scope.id)) continue;
      ids[entry.name] = entry.scope.id;
      if (entry.scope.id != CurrentTask()->task.id) names.push_back(entry.name);
    }
    for (const auto& name : FuzzyFilter(names, wanted_)) {
      offers_.push_back({Offer::Kind::kList, ids[name], name, ""});
    }
    if (wanted_.find_first_not_of(' ') != std::string::npos &&
        !ids.contains(wanted_)) {
      offers_.push_back({Offer::Kind::kList,
                         std::string(kInbox) + "/" + wanted_,
                         Tr("Create list \"{0}\"", wanted_), ""});
    }
  }

  void AcceptList(const std::string& id) {
    mode_ = back_;
    const std::size_t at = board_at_;
    EditBoard([&] {
      return board_.File(at, id, Now());
    });
    SettleBoard(at);
    if (status_.empty()) status_ = Tr("Moved to {0}", TaskListName(id));
  }

  void RefreshBoard() {
    offers_setup_ = query_.empty() && entries_.empty() &&
                    sync::OffersSetup(workspace_.Root());
    const Moment now = Now();
    day_ = now.day;
    board_.Refresh(now);
    const auto count = board_.Rows().size();
    if (board_at_ >= count) board_at_ = count - 1;
    if (!Actionable(board_at_)) StepBoard(1);
    if (!Actionable(board_at_)) StepBoard(-1);
    FollowTask();
  }

  // The task that is open in its place ---------------------------------------

  void OpenTask() {
    const auto* row = CurrentTask();
    if (row == nullptr) return ActOnRow();
    if (!Save()) return;
    status_.clear();
    auto details = board_.Open(board_at_);
    if (!details) {
      status_ = Tr("That task is not there any more");
      return RefreshBoard();
    }
    open_in_ = row->task.id;
    TaskPanel::Handlers handlers;
    handlers.change = [this](const TaskDetails& seen,
                             const DetailChange& change) {
      return ChangeTask(seen, change);
    };
    handlers.gone = [this](const std::string& typed) {
      LoseTask(typed);
    };
    handlers.date = [this] {
      SetDate();
    };
    handlers.note = [this] {
      OpenSelected();
    };
    handlers.undo = [this] {
      UndoTask();
    };
    handlers.close = [this] {
      CloseTask();
    };
    task_ =
        std::make_shared<TaskPanel>(std::move(*details), std::move(handlers));
    Add(task_);
    FollowTask();
  }

  // Writes what was typed, and closes it unless something is left to be chosen.
  bool CloseTask() {
    if (!task_) return true;
    if (!task_->Commit()) return false;
    DropTask();
    return true;
  }

  void DropTask() {
    if (const auto task = std::exchange(task_, nullptr)) task->Detach();
  }

  std::optional<DetailOutcome> ChangeTask(const TaskDetails& seen,
                                          const DetailChange& change) {
    if (!Save()) return std::nullopt;
    status_.clear();
    auto outcome = board_.Change(open_in_, seen, change, Now());
    AdoptAll();
    Relist();
    board_at_ = board_.RowOf(open_in_, outcome.task).value_or(board_at_);
    return outcome;
  }

  void LoseTask(const std::string& typed) {
    DropTask();
    status_ = Tr("That task is not there any more");
    if (typed.empty() || !host_.copy) return;
    host_.copy(typed);
    status_ =
        Tr("That task is not there any more. What you wrote can be pasted");
  }

  // Goes to the row of the open task, and shows what it says now.
  void FollowTask() {
    if (!task_ || task_->Busy()) return;
    auto now = board_.Again(open_in_, task_->Seen());
    const auto row = now ? board_.RowOf(open_in_, *now) : std::nullopt;
    if (!row) {
      const std::string typed = task_->Unsaved();
      return now && typed.empty() ? DropTask() : LoseTask(typed);
    }
    board_at_ = *row;
    const auto& due = board_.Rows()[*row].task.task.due;
    task_->Update(std::move(*now), due ? DateLabel(*due, Now()) : "");
  }

  // Whether a row can be selected.
  bool Actionable(std::size_t row) const {
    if (row >= board_.Rows().size()) return false;
    return board_.Rows()[row].Acts();
  }

  // The selected task, if one is.
  const TaskRow* CurrentTask() const {
    if (!Actionable(board_at_)) return nullptr;
    const auto& row = board_.Rows()[board_at_];
    return row.kind == TaskRow::Kind::kTask ? &row : nullptr;
  }

  void StepBoard(int step) {
    const auto count = std::ssize(board_.Rows());
    for (auto row = static_cast<std::ptrdiff_t>(board_at_) + step;
         row >= 0 && row < count; row += step) {
      if (!Actionable(static_cast<std::size_t>(row))) continue;
      board_at_ = static_cast<std::size_t>(row);
      return;
    }
  }

  // Shows in the tabs what was written in their files.
  void AdoptAll() {
    for (auto* tab : AllTabs()) {
      if (!tab->session.Refresh()) continue;
      if (tab->session.Id().empty()) {
        Drop(*tab);
      } else if (tab->session.ReadOnly()) {
        LoadAgain(*tab);
      } else {
        tab->editor->Adopt(tab->session.Contents());
      }
    }
  }

  // Changes files, and then the tabs that show them.
  template <typename Action>
  void EditBoard(Action action) {
    if (!Save()) return;
    status_.clear();
    const auto* row = CurrentTask();
    const std::string title = row != nullptr ? row->title : "";
    const bool done = action();
    AdoptAll();
    Relist();
    // The same one, if it moved a little.
    for (std::size_t i = 0; !task_ && i < board_.Rows().size(); ++i) {
      if (Actionable(i) && board_.Rows()[i].title == title) {
        board_at_ = i;
        break;
      }
    }
    if (!done) status_ = Tr("That task is not there any more");
  }

  void TickSelected() {
    if (CurrentTask() == nullptr) return ActOnRow();
    EditBoard([this] {
      return board_.Tick(board_at_, Now());
    });
  }

  void UndoTask() {
    EditBoard([this] {
      return board_.Undo(Now());
    });
  }

  // Does what a row that is no task is for.
  void ActOnRow() {
    if (!Actionable(board_at_)) return;
    const auto& row = board_.Rows()[board_at_];
    if (row.kind == TaskRow::Kind::kFold) return board_.Fold(Now());
    if (row.kind == TaskRow::Kind::kMore) return ShowTasks({});
    if (row.kind == TaskRow::Kind::kFind) return QuickOpen();
    const std::string id = row.task.id;
    LeaveBoard();
    query_.clear();
    Show(id);
    if (tab_->session.Id() != id) return;
    tab_->kept = true;
    Edit();
  }

  void OpenSelected() {
    const auto* row = CurrentTask();
    if (row == nullptr) return ActOnRow();
    const DueTask due = row->task;
    LeaveBoard();
    if (mode_ == Mode::kBoard) return;
    query_.clear();
    const bool same = due.id == tab_->session.Id();
    Show(due.id);
    if (tab_->session.Id() != due.id) return;
    const auto at = EndOfTask(tab_->editor->Text(), due.task);
    if (same) LeaveFor(at);
    tab_->kept = true;
    Edit();
    tab_->editor->SetCursor(at);
  }

  // False for the keys that mean the same everywhere.
  bool HandleBoard(const Event& event) {
    if (ChooseWelcome(event)) return true;
    const std::string key = event.is_character() ? event.input() : "";
    if (event != Event::CtrlZ && key != "u") gone_.clear();
    if (event == Event::ArrowUp || key == "k") {
      StepBoard(-1);
    } else if (event == Event::ArrowDown || key == "j") {
      StepBoard(1);
    } else if (event == Event::PageUp || event == Event::PageDown) {
      for (int i = 0; i < 10; ++i) StepBoard(event == Event::PageUp ? -1 : 1);
    } else if (key == " ") {
      TickSelected();
    } else if (event == Event::Return) {
      OpenTask();
    } else if (key == "o" && CurrentTask() != nullptr) {
      OpenSelected();
    } else if (event == Event::CtrlZ || key == "u") {
      gone_.empty() ? UndoTask() : RestoreList();
    } else if (key == "a" || (key == "n" && !HomeShown())) {
      AskName(Naming::kTask);
    } else if (key == "n") {
      LeaveBoard();
      NewNote();
    } else if (!HomeShown() && (event == Event::ArrowLeft || key == "h")) {
      StepEntry(-1);
    } else if (!HomeShown() && (event == Event::ArrowRight || key == "l")) {
      StepEntry(1);
    } else if (key == "m") {
      AskList();
    } else if (event == Event::Delete) {
      DeleteTask();
    } else if (key == "f" && !HomeShown()) {
      NewList();
    } else if (event == Event::F2 || key == "r") {
      if (Target()) AskName(Naming::kRename);
    } else if (key == "d") {
      AskTrash();
    } else if (key == "o" && !board_.Scope().id.empty()) {
      const std::string id = board_.Scope().id;
      LeaveBoard();
      Show(id);
    } else if (event == Event::CtrlB) {
      ToggleSidebar();
    } else if (key == ",") {
      OpenSettings();
    } else if (key == ">") {
      return false;
    } else if (event == Event::Escape || event == Event::CtrlW || key == "q" ||
               key == "g") {
      key == "g" && HomeShown() ? ShowTasks({}) : LeaveBoard();
    } else if (key == ":" || key == "/") {
      LeaveBoard();
      return false;
    } else if (!key.empty() || event == Event::ArrowLeft ||
               event == Event::ArrowRight) {
      return true;
    } else {
      if (event == Event::CtrlP || AsksForCommands(event)) return false;
      LeaveBoard();
      return false;
    }
    return true;
  }

  void PointBoard(const ftxui::Mouse& mouse) {
    using ftxui::Mouse;
    if (mouse.button == Mouse::WheelUp || mouse.button == Mouse::WheelDown) {
      return StepBoard(mouse.button == Mouse::WheelUp ? -1 : 1);
    }
    if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed) return;
    if (task_ && task_box_.Contain(mouse.x, mouse.y)) {
      const auto task = task_;
      return task->Point(mouse);
    }
    auto row =
        board_top_ + static_cast<std::size_t>(mouse.y - board_box_.y_min);
    if (task_) {
      const bool same = row == board_at_;
      if (mouse.y > task_box_.y_max) {
        row -= static_cast<std::size_t>(task_box_.y_max - task_box_.y_min + 1);
      }
      if (!CloseTask() || same) return;
    }
    if (!Actionable(row)) return;
    board_at_ = row;
    const int x = mouse.x - board_box_.x_min;
    if (CurrentTask() == nullptr) return ActOnRow();
    if (x <= 2) return TickSelected();
    const auto& when = board_.Rows()[row].when;
    if (x < when_column_ && x >= when_column_ - ftxui::string_width(when)) {
      return SetDate();
    }
    OpenTask();
  }

  Element BoardBody(const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    using Kind = TaskRow::Kind;
    board_box_ = box;
    const auto& rows = board_.Rows();
    const int columns = box.x_max - box.x_min + 1;
    const auto height = static_cast<std::size_t>(
        std::max(board_box_.y_max - board_box_.y_min + 1, 1));
    // The first task brings its heading along.
    const std::size_t first = board_at_ <= 1 ? 0 : board_at_;
    board_top_ = std::min(board_top_, first);
    if (board_at_ >= board_top_ + height) board_top_ = board_at_ - height + 1;
    Element open;
    if (task_) {
      open = task_->Draw(columns);
      open->ComputeRequirement();
      // Its row and all of it, if they fit.
      const auto high = static_cast<std::size_t>(open->requirement().min_y) + 1;
      if (board_at_ + high > board_top_ + height) {
        board_top_ = high >= height ? board_at_ : board_at_ + high - height;
      }
    }
    int when_width = 0;
    for (const auto& row : rows) {
      if (row.kind != Kind::kTask && row.kind != Kind::kNote) continue;
      when_width = std::max(when_width, string_width(WhenOf(row)));
    }
    // What to do matters more than where it is written.
    const bool named = board_.Scope().kind != TaskScope::Kind::kNote;
    const int note_width =
        columns < 40 || !named ? 0 : std::min(columns / 4, 24);
    when_column_ = columns - note_width - 2;
    const int title_width = when_column_ - when_width - 5;
    Elements shown;
    if (Welcomes()) {
      shown.push_back(WelcomeView());
      return vbox(std::move(shown));
    }
    const auto last = std::min(rows.size(), board_top_ + height);
    for (std::size_t i = board_top_; i < last; ++i) {
      const TaskRow& row = rows[i];
      if (row.kind == Kind::kHeading) {
        shown.push_back(hbox({text(" " + row.title) | bold,
                              text("  " + row.when) | color(Colours().muted)}));
        continue;
      }
      if (row.kind == Kind::kRemark) {
        shown.push_back(text("   " + row.title) | color(Colours().muted));
        continue;
      }
      Element line;
      if (row.kind == Kind::kContinue) {
        line = hbox({text(" ⏎ ") | color(Colours().accent),
                     text(Tr("Continue:") + " ") | color(Colours().muted),
                     text(Shorten(Printable(row.title), title_width)) | bold,
                     text("  " + Shorten(Printable(row.note), note_width)) |
                         color(Colours().muted),
                     filler()});
      } else if (row.kind == Kind::kNote) {
        const std::string name = Shorten(Printable(row.title), title_width);
        const int room = title_width - string_width(name) - 2;
        line = hbox(
            {text("   " + name),
             text(room > 2 ? "  " + Shorten(Printable(row.note), room) : "") |
                 color(Colours().muted),
             filler(), text(row.when + " ") | color(Colours().muted)});
      } else if (row.kind == Kind::kMore) {
        line =
            hbox({text("   " + row.title) | color(Colours().link), filler()});
      } else if (row.kind == Kind::kFind) {
        line = hbox({text("   " + row.title) | color(Colours().link), filler(),
                     text("Ctrl+P ") | color(Colours().muted)});
      } else if (row.kind == Kind::kFold) {
        line = hbox({text(row.open ? " ▾ " : " ▸ "), text(row.title),
                     text("  " + row.when) | color(Colours().muted), filler()});
      } else {
        const bool done = row.task.task.done;
        const std::string steps = row.steps.empty() ? "" : "  " + row.steps;
        auto title = text(
            Shorten(Printable(row.title), title_width - string_width(steps)));
        if (done) title = title | color(Colours().muted) | strikethrough;
        title = hbox({std::move(title), text(steps) | color(Colours().muted),
                      filler()}) |
                size(WIDTH, EQUAL, title_width);
        const std::string when = WhenOf(row);
        const int blanks = when_width - string_width(when);
        line =
            hbox({text(done ? " ☑ " : " ☐ ") | color(Colours().accent),
                  std::move(title),
                  text(std::string(static_cast<std::size_t>(2 + blanks), ' ')),
                  text(when) | color(row.overdue ? Colours().overdue
                                     : done      ? Colours().muted
                                                 : Colours().date),
                  text("  " + Shorten(Printable(row.note), note_width)) |
                      color(row.linked ? Colours().link : Colours().muted),
                  filler()});
      }
      if (i == board_at_) line = line | bold | Picked() | reflect(cursor_box_);
      shown.push_back(std::move(line));
      if (i == board_at_ && open) {
        shown.push_back(std::move(open) | reflect(task_box_) | yframe |
                        size(HEIGHT, LESS_THAN, static_cast<int>(height)));
      }
    }
    return vbox(std::move(shown));
  }

  void QuickOpen() { OpenPalette(""); }
  void CommandPalette() { OpenPalette(">"); }

  void OpenPalette(std::string wanted) {
    if (!Save()) return;
    back_ = Here();
    mode_ = Mode::kPalette;
    status_.clear();
    // It may have changed since.
    peeked_ = {};
    wanted_ = std::move(wanted);
    line_cursor_ = static_cast<int>(wanted_.size());
    visits_.Keep();
    finder_.emplace(workspace_, tab_->session.Id());
    FillPalette();
  }

  void InsertFile() {
    if (!EditNote()) return;
    if (tab_->session.ReadOnly()) return;
    if (folder_.empty()) {
      for (const char* name : {"MANDUA_FILES", "HOME"}) {
        const char* value = std::getenv(name);
        if (value != nullptr && std::filesystem::is_directory(value)) {
          folder_ = value;
          break;
        }
      }
      if (folder_.empty()) folder_ = "/";
    }
    files_ = ListFolder(folder_);
    back_ = Mode::kEditor;
    mode_ = Mode::kFiles;
    wanted_.clear();
    status_.clear();
    FillPalette();
  }

  void OpenFolder(const std::filesystem::path& folder) {
    // First, as it fails for folders that cannot be read.
    files_ = ListFolder(folder);
    const std::string from = (folder_.filename().string()) + "/";
    folder_ = folder;
    wanted_.clear();
    line_cursor_ = 0;
    FillPalette();
    for (std::size_t i = 0; i < offers_.size(); ++i) {
      if (offers_[i].key == from) offered_ = i;
    }
  }

  void FolderAround() {
    if (folder_.has_relative_path()) OpenFolder(folder_.parent_path());
  }

  // A typed path goes to its folder, and what follows filters it.
  void FollowPath() {
    const auto slash = wanted_.find_last_of('/');
    if (slash == std::string::npos) return;
    std::string typed = wanted_.substr(0, slash + 1);
    const char* home = std::getenv("HOME");
    if (typed.starts_with("~/") && home != nullptr) {
      typed = home + typed.substr(1);
    }
    auto folder = (folder_ / typed).lexically_normal();
    if (!folder.has_filename() && folder.has_relative_path()) {
      folder = folder.parent_path();
    }
    std::error_code ignored;
    if (!std::filesystem::is_directory(folder, ignored)) return;
    const std::string rest = wanted_.substr(slash + 1);
    OpenFolder(folder);
    wanted_ = rest;
    line_cursor_ = static_cast<int>(rest.size());
  }

  void FillFiles() {
    FollowPath();
    offers_.clear();
    offered_ = 0;
    std::vector<std::string> names;
    std::map<std::string, std::string> details;
    for (const auto& file : files_) {
      if (file.name.starts_with('.') && !wanted_.starts_with('.')) continue;
      names.push_back(file.name + (file.folder ? "/" : ""));
      if (!file.folder) details[names.back()] = SizeText(file.size);
    }
    if (wanted_.empty() && folder_.has_relative_path()) {
      offers_.push_back({Offer::Kind::kFolder, "..", "..", ""});
    }
    for (const auto& name : FuzzyFilter(names, wanted_)) {
      const auto kind =
          name.ends_with('/') ? Offer::Kind::kFolder : Offer::Kind::kFile;
      offers_.push_back({kind, name, name, details[name]});
    }
  }

  void AcceptFile(const Offer& offer) {
    status_.clear();
    if (offer.key == "..") return FolderAround();
    if (offer.kind == Offer::Kind::kFolder) {
      return OpenFolder(folder_ / offer.key.substr(0, offer.key.size() - 1));
    }
    const auto added = workspace_.Attach(tab_->session.Id(), offer.key,
                                         ReadForNote(folder_ / offer.key));
    mode_ = back_;
    tab_->editor->Paste(added.markdown);
    status_ = Tr("Added {0}", added.path);
  }

  Element FilesView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    std::string place = folder_.string();
    if (string_width(place) > kPaletteWidth / 2) {
      place = "…/" + folder_.filename().string();
    }
    if (!place.ends_with('/')) place += "/";
    return Overlay(hbox({text(Printable(place)) | color(Colours().muted),
                         Field(palette_) | flex}),
                   offers_, offered_);
  }

  void FillPalette() {
    if (mode_ == Mode::kFiles) return FillFiles();
    if (mode_ == Mode::kLists) return FillLists();
    if (mode_ == Mode::kOrders) return FillOrders();
    if (mode_ == Mode::kFolders) return FillFolders();
    offers_.clear();
    offered_ = 0;
    if (wanted_.starts_with('>')) {
      std::vector<std::string> titles;
      for (const auto& action : Actions()) {
        if (action.id != CommandId::kPalette) {
          titles.push_back(Tr(CommandTitle(action.id)));
        }
      }
      for (const auto& title :
           FuzzyFilter(titles, std::string_view(wanted_).substr(1))) {
        offers_.push_back(
            {Offer::Kind::kCommand, title, title, Named(title)->keys});
      }
      return;
    }
    bool by_text = false;
    auto found = finder_->Find(wanted_);
    std::vector<std::string> ids;
    ids.reserve(found.size());
    for (const auto& note : found) ids.push_back(note.id);
    // Those found by name have their folder beside them.
    const auto names = NamesApart(ids);
    for (std::size_t i = 0; i < found.size(); ++i) {
      auto& note = found[i];
      if (note.by_text && !std::exchange(by_text, true)) {
        offers_.push_back({Offer::Kind::kHeading, "", Tr("In the text"), ""});
      }
      Offer offer{Offer::Kind::kNote, std::move(note.id),
                  std::move(note.name.text), ""};
      if (note.by_text) {
        offer.label = names[i];
        offer.line = std::move(note.line);
        offer.at = note.at;
      } else {
        offer.marks = std::move(note.name.marks);
        offer.detail = std::move(note.folder.text);
      }
      offers_.push_back(std::move(offer));
    }
    if (finder_->MoreTexts()) {
      offers_.push_back({Offer::Kind::kMore, wanted_,
                         Tr("There are more: see all in the list"), ""});
    }
    if (!finder_->Exists(wanted_) &&
        wanted_.find_first_not_of(' ') != std::string::npos) {
      offers_.push_back(
          {Offer::Kind::kCreate, wanted_, Tr("Create \"{0}\"", wanted_), ""});
    }
    if (!offers_.empty() && IsHeading(0)) StepOffer(1);
  }

  bool IsHeading(std::size_t index) const {
    return offers_[index].kind == Offer::Kind::kHeading;
  }

  // Goes around the ends.
  void StepOffer(int step) {
    const auto count = static_cast<int>(offers_.size());
    if (count == 0) return;
    auto next = static_cast<int>(offered_);
    do {
      next = (next + step + count) % count;
    } while (IsHeading(static_cast<std::size_t>(next)));
    offered_ = static_cast<std::size_t>(next);
  }

  static const Action* Named(std::string_view title) {
    const auto actions = Actions();
    return &*std::find_if(actions.begin(), actions.end(),
                          [title](const Action& action) {
                            return Tr(CommandTitle(action.id)) == title;
                          });
  }

  void HandlePalette(Event event) {
    const bool to_commands = AsksForCommands(event);
    if ((mode_ == Mode::kLists || mode_ == Mode::kOrders ||
         mode_ == Mode::kFolders) &&
        (to_commands || event == Event::CtrlP)) {
      mode_ = back_;
    } else if (to_commands || event == Event::CtrlP) {
      // The key of what is shown closes it, and the other one goes there.
      if (mode_ == Mode::kFiles || to_commands == wanted_.starts_with('>')) {
        mode_ = back_;
        return;
      }
      wanted_ = to_commands ? ">" : "";
      line_cursor_ = static_cast<int>(wanted_.size());
      FillPalette();
    } else if (event == Event::Escape) {
      mode_ = back_;
    } else if (event == Event::ArrowUp) {
      StepOffer(-1);
    } else if (event == Event::ArrowDown) {
      StepOffer(1);
    } else if (event == Event::Return) {
      Accept(offered_);
    } else if (mode_ == Mode::kFiles && event == Event::Backspace &&
               wanted_.empty()) {
      FolderAround();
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
      const auto row =
          offers_top_ + static_cast<std::size_t>(mouse.y - offers_box_.y_min);
      // Not what is hidden where it says that there is more.
      if (row < offers_end_) Accept(row);
      return;
    }
    if (!palette_box_.Contain(mouse.x, mouse.y)) mode_ = back_;
  }

  void Accept(std::size_t index) {
    if (index >= offers_.size() || IsHeading(index)) return;
    // By value, as the command may open the palette again.
    const Offer offer = offers_[index];
    if (mode_ == Mode::kFiles) return AcceptFile(offer);
    if (mode_ == Mode::kLists) return AcceptList(offer.key);
    if (mode_ == Mode::kFolders) return AcceptFolder(offer.key);
    if (mode_ == Mode::kOrders) return SortBy(NoteOrderOf(offer.key));
    mode_ = back_;
    if (offer.kind == Offer::Kind::kCommand) {
      RunAction(*Named(offer.key));
    } else if (offer.kind == Offer::Kind::kCreate) {
      CreateNote(offer.key);
    } else if (offer.kind == Offer::Kind::kMore) {
      return SearchFor(offer.key);
    } else {
      query_.clear();
      if (offer.at && offer.key == tab_->session.Id()) LeaveFor(*offer.at);
      Show(offer.key);
      tab_->kept = true;
      Edit();
      if (offer.at) tab_->editor->SetCursor(*offer.at);
    }
    if (offer.kind == Offer::Kind::kCommand) return;
    // It was chosen, however soon it is left.
    visits_.Show(tab_->session.Id());
    visits_.Keep();
  }

  // Columns for the note selected in the palette.
  int PeekRoom() const {
    const int columns = screen_box_.x_max - screen_box_.x_min + 1;
    // Its border, the line before it and a little of what is behind.
    return std::min(columns - kPaletteWidth - 5, kMostPeekColumns);
  }

  Element PaletteView() {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const int room = PeekRoom();
    if (mode_ == Mode::kOrders) {
      return Overlay(hbox({text(Tr("Sort by:") + " ") | color(Colours().muted),
                           Field(palette_) | flex}),
                     offers_, offered_);
    }
    if (mode_ == Mode::kLists || mode_ == Mode::kFolders) {
      return Overlay(hbox({text(Tr("Move to:") + " ") | color(Colours().muted),
                           Field(palette_) | flex}),
                     offers_, offered_);
    }
    if (wanted_.starts_with('>') || room < kPeekColumns) {
      return Overlay(Field(palette_), offers_, offered_);
    }
    return Overlay(Field(palette_), offers_, offered_, room);
  }

  // The note selected in the palette, formatted.
  Element PeekView() {
    const Offer* offer =
        offered_ < offers_.size() ? &offers_[offered_] : nullptr;
    if (offer == nullptr || offer->kind != Offer::Kind::kNote) {
      return ftxui::text("");
    }
    const auto place = std::pair(offer->key, offer->at);
    if (peeked_ != place) {
      peeked_ = place;
      const auto contents = workspace_.Read(offer->key).value_or("");
      peek_blocks_ = markdown::Parse(
          IsValidUtf8(contents)
              ? Printable(PreviewSource(contents, offer->at.value_or(0)))
              : Tr("*This file is not UTF-8 text.*"));
    }
    peek_targets_ = {};
    return RenderMarkdown(peek_blocks_, peek_targets_, diagrams_, PeekRoom()) |
           ftxui::focusPosition(0, 0) | ftxui::yframe;
  }

  static Element OfferRow(const Offer& offer, int columns) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    if (offer.kind == Offer::Kind::kHeading) {
      return text(" " + offer.label) | color(Colours().muted) | underlined;
    }
    Elements row{text(" ")};
    int left = columns - 2;
    if (offer.at) {
      left = AddMarked(row, ShortenName({offer.label, {}}, left / 2), left / 2,
                       Colours().text) +
             left - left / 2;
      row.push_back(text("  "));
      AddMarked(row, offer.line, left - 2, Colours().muted);
      return hbox(std::move(row));
    }
    // The name matters more than the folder.
    left = AddMarked(row, ShortenName({offer.label, offer.marks}, left), left,
                     Colours().text);
    const std::string detail = Printable(offer.detail);
    row.push_back(filler());
    if (left > 4) {
      row.push_back(text("  " + detail.substr(0, Fitting(detail, left - 2))) |
                    color(Colours().muted));
    }
    row.push_back(text(" "));
    return hbox(std::move(row));
  }

  // A box over the screen with a heading and rows, one of them selected.
  Element Overlay(Element heading, std::vector<Offer> offers,
                  std::size_t selected, int peek_columns = 0) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    auto list = std::make_shared<Placed>([this, offers = std::move(offers),
                                          selected](const Box& box) {
      offers_box_ = box;
      const auto height =
          static_cast<std::size_t>(std::max(box.y_max - box.y_min + 1, 1));
      offers_top_ = std::min(offers_top_, selected);
      // One row of the room says how many are still below.
      const auto end = [&] {
        const bool all = offers_top_ + height >= offers.size() || height == 1;
        return offers_top_ + height - (all ? 0 : 1);
      };
      while (selected >= end()) ++offers_top_;
      Elements rows;
      if (offers.empty()) {
        rows.push_back(text(" " + Tr("Nothing matches")) |
                       color(Colours().muted));
      }
      const auto last = std::min(offers.size(), end());
      offers_end_ = last;
      for (std::size_t i = offers_top_; i < last; ++i) {
        auto row = OfferRow(offers[i], box.x_max - box.x_min + 1);
        // The cursor stays in the text, where one is typing.
        if (i == selected) row = row | Picked() | bold;
        rows.push_back(std::move(row));
      }
      if (last < offers.size() && height > 1) {
        const auto below = static_cast<int>(offers.size() - last);
        rows.push_back(
            text(" " + Trn(below, "1 more below", "{0} more below")) |
            color(Colours().muted));
      }
      return vbox(std::move(rows));
    });
    Element content = std::move(list);
    if (peek_columns > 0) {
      content =
          hbox({std::move(content) | size(WIDTH, EQUAL, kPaletteWidth - 2),
                separator(), text(" "),
                PeekView() | size(WIDTH, EQUAL, peek_columns - 1)}) |
          flex;
      peek_columns += 1;
    }
    auto box = vbox({hbox({text(" "), std::move(heading) | flex}), separator(),
                     std::move(content)}) |
               border | size(WIDTH, EQUAL, kPaletteWidth + peek_columns) |
               size(HEIGHT, EQUAL, kPaletteRows + 4) |
               bgcolor(Colours().sidebar) | clear_under | reflect(palette_box_);
    return vbox({text(""), hbox({filler(), std::move(box), filler()})});
  }

  void Quit() {
    if (mode_ == Mode::kSetup && !panel_->MayLeave()) {
      // Says why.
      panel_->OnEvent(Event::Escape);
      return;
    }
    if (Editing()) tab_->editor->FinishDate();
    const bool closed = CloseTask();
    if ((closed && Save()) || quit_armed_) {
      quit_done_ = true;
      return quit_();
    }
    quit_armed_ = true;
  }

  bool Dirty() const {
    return !tab_->session.Id().empty() && !tab_->session.ReadOnly() &&
           tab_->editor->Text() != tab_->session.Contents();
  }

  bool Save() {
    if (!Dirty()) return true;
    try {
      const std::string before = tab_->session.Id();
      const auto result = tab_->session.Save(tab_->editor->Text());
      unsaved_.clear();
      if (result && result->conflict) {
        if (!chosen_.folder) chosen_.path = result->id;
        Relist();
        notice_ = Tr("Another program changed {0}. What you wrote is in {1}",
                     before, result->id) +
                  " " + Tr("(Esc to dismiss)");
      }
      // The lines found may be elsewhere now, or gone.
      if (result && Searching()) List();
      if (result && !Searching() && !dates_.empty() &&
          saved_ != tab_->session.Id()) {
        // By date it goes to its place, once.
        Relist();
        saved_ = tab_->session.Id();
      } else if (result) {
        RefreshBoard();
        MarkMissing(*tab_);
      }
      return true;
    } catch (const std::exception& error) {
      unsaved_ = NotSaved(tab_->session.Id(), error.what());
      if (host_.schedule) host_.schedule(kSaveAgainMilliseconds);
      return false;
    }
  }

  // Shows a note, in the preview tab of the focused pane unless it has a tab
  // already. The note shown before is taken to be saved.
  void Open(const std::string& id, bool glance = false) {
    if (id != tab_->session.Id()) LeaveNote(glance);
    OpenTab(id);
  }

  // The same, when it is no jump.
  void OpenTab(const std::string& id) {
    if (auto* tab = TabOf(id)) return Activate(*tab);
    auto tab = NewTab();
    if (!tab->session.Open(id)) return;
    LoadAgain(*tab);
    auto& tabs = pane_->tabs;
    const auto preview =
        std::find_if(tabs.begin(), tabs.end(), [](const auto& candidate) {
          return !candidate->kept;
        });
    Tab& opened = *tab;
    if (preview == tabs.end()) {
      tabs.push_back(std::move(tab));
    } else {
      opened.editor->Inherit(*(*preview)->editor);
      opened.beside = (*preview)->beside;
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
      if (host_.schedule) {
        host_.schedule(saving_pause_.Typed(settings_.autosave_ms));
      }
    };
    callbacks.run = [this](const TypedCommand& command) {
      typed_ = command;
    };
    callbacks.draw = [this](const std::string& source, int columns) {
      return diagrams_.Text(source, columns);
    };
    auto tab = std::make_unique<Tab>(
        workspace_, ftxui::Make<Editor>(settings_, std::move(callbacks)));
    Add(tab->editor);
    return tab;
  }

  std::vector<Tab*> AllTabs() {
    std::vector<Tab*> tabs;
    for (auto* pane : Leaves(*root_)) {
      for (const auto& tab : pane->tabs) tabs.push_back(tab.get());
    }
    return tabs;
  }

  Tab* TabOf(const std::string& id) {
    for (auto* tab : AllTabs()) {
      if (tab->session.Id() == id) return tab;
    }
    return nullptr;
  }

  Pane* PaneOf(const Tab& tab) {
    for (auto* pane : Leaves(*root_)) {
      for (const auto& candidate : pane->tabs) {
        if (candidate.get() == &tab) return pane;
      }
    }
    return nullptr;
  }

  void Activate(Tab& tab) {
    if (auto* pane = PaneOf(tab)) {
      pane_ = pane;
      pane_->shown = &tab;
    }
    if (&tab != tab_) {
      tab_->editor->SetEditing(false);
      tab.editor->Inherit(*tab_->editor);
      tab_ = &tab;
    }
    list_follow_ = true;
    strayed_ = false;
    if (tab.session.Refresh()) {
      if (tab.session.Id().empty()) return Drop(tab);
      LoadAgain(tab);
    }
    tab.editor->SetEditing(Editing());
  }

  // Closes a pane that has no tabs left, unless it is the only one.
  void Tidy(Pane& pane) {
    sizing_ = nullptr;
    if (!pane.tabs.empty() || pane.parent == nullptr) return;
    const bool focused = &pane == pane_;
    Pane& neighbour = ClosePane(root_, pane);
    if (focused) pane_ = &neighbour;
  }

  // Takes a tab away, and shows its neighbour if it was the one shown.
  void Drop(Tab& tab) {
    Pane* pane = PaneOf(tab);
    if (pane == nullptr) return;
    // Kept until its successor has taken over the registers.
    const auto gone = TakeTab(*pane, tab);
    Tidy(*pane);
    if (tab_ == gone.get()) {
      Activate(pane_->shown != nullptr ? *pane_->shown : *blank_);
    }
    gone->editor->Detach();
  }

  // Follows changes to the notes that are not being edited.
  void RefreshOthers() {
    for (auto* tab : AllTabs()) {
      if (tab == tab_ || !tab->session.Refresh()) continue;
      if (tab->session.Id().empty()) {
        Drop(*tab);
      } else {
        LoadAgain(*tab);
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
    if (Editing()) tab_->editor->FinishDate();
    if (!Save()) return;
    if (mode_ == Mode::kFind || mode_ == Mode::kFormat) mode_ = Mode::kEditor;
    if (&tab != tab_) LeaveNote();
    Activate(tab);
    ShowTab();
  }

  void StepTab(std::ptrdiff_t step) {
    const auto& tabs = pane_->tabs;
    const auto count = std::ssize(tabs);
    for (std::ptrdiff_t i = 0; i < count; ++i) {
      if (tabs[static_cast<std::size_t>(i)].get() != tab_) continue;
      return SwitchTo(
          *tabs[static_cast<std::size_t>((i + step + count) % count)]);
    }
  }
  void NextTab() { StepTab(1); }
  void PreviousTab() { StepTab(-1); }

  // Along the row of its pane, up to its ends.
  void MoveTab(std::ptrdiff_t step) {
    auto& tabs = pane_->tabs;
    const auto here =
        std::find_if(tabs.begin(), tabs.end(), [this](const auto& tab) {
          return tab.get() == tab_;
        });
    const auto to = here - tabs.begin() + step;
    if (here == tabs.end() || to < 0 || to >= std::ssize(tabs)) return;
    tab_->kept = true;
    std::iter_swap(here, here + step);
  }
  void MoveTabRight() { MoveTab(1); }
  void MoveTabLeft() { MoveTab(-1); }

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

  // Closes tabs of which none is shown in the focused pane.
  void CloseTabs(const std::vector<Tab*>& tabs) {
    for (auto* tab : tabs) {
      closed_.push_back(tab->session.Id());
      Drop(*tab);
    }
  }

  void CloseOthers() {
    if (!NoteOpen() || !Save()) return;
    std::vector<Tab*> others;
    for (const auto& tab : pane_->tabs) {
      if (tab.get() != tab_) others.push_back(tab.get());
    }
    CloseTabs(others);
  }

  void CloseRight() {
    if (!NoteOpen() || !Save()) return;
    std::vector<Tab*> after;
    bool right = false;
    for (const auto& tab : pane_->tabs) {
      if (right) after.push_back(tab.get());
      right = right || tab.get() == tab_;
    }
    CloseTabs(after);
  }

  void CloseAll() {
    if (!NoteOpen() || !Save()) return;
    auto others = AllTabs();
    std::erase(others, tab_);
    CloseTabs(others);
    CloseCurrent();
  }

  void StepPane(std::ptrdiff_t step) {
    const auto panes = Leaves(*root_);
    if (panes.size() < 2) {
      status_ = Tr("There is only one pane");
      return;
    }
    const auto here = std::find(panes.begin(), panes.end(), pane_);
    const auto count = std::ssize(panes);
    const auto next = (here - panes.begin() + step + count) % count;
    SwitchTo(*panes[static_cast<std::size_t>(next)]->shown);
  }
  void NextPane() { StepPane(1); }

  void Split(DropZone side) {
    if (!NoteOpen()) return;
    if (pane_->tabs.size() < 2) {
      status_ = Tr("Open another note first: splitting moves the tab shown");
    } else if (!CanSplit(*pane_, side)) {
      status_ = Tr("There is no room for another pane");
    } else {
      Place(tab_->session.Id(), {pane_, side, 0, {}});
    }
  }
  void SplitRight() { Split(DropZone::kRight); }
  void SplitDown() { Split(DropZone::kBottom); }

  // Puts a note somewhere among the panes, opening it if it is not open.
  void Place(const std::string& id, const Landing& at) {
    if (!Save()) return;
    Tab* tab = TabOf(id);
    Pane* from = tab != nullptr ? PaneOf(*tab) : nullptr;
    std::unique_ptr<Tab> moved;
    std::size_t index = at.index;
    if (tab == nullptr) {
      moved = NewTab();
      if (!moved->session.Open(id)) return;
      LoadAgain(*moved);
      tab = moved.get();
    } else {
      if (from == at.pane) {
        const auto here = std::find_if(from->tabs.begin(), from->tabs.end(),
                                       [tab](const auto& candidate) {
                                         return candidate.get() == tab;
                                       }) -
                          from->tabs.begin();
        if (static_cast<std::size_t>(here) < index) --index;
      }
      moved = TakeTab(*from, *tab);
    }
    Pane& to = at.zone == DropZone::kCenter
                   ? *at.pane
                   : SplitPane(root_, *at.pane, at.zone);
    if (&to != at.pane) index = 0;
    index = std::min(index, to.tabs.size());
    to.tabs.insert(to.tabs.begin() + static_cast<std::ptrdiff_t>(index),
                   std::move(moved));
    to.shown = tab;
    tab->kept = true;
    if (from != nullptr) Tidy(*from);
    if (mode_ == Mode::kFind || mode_ == Mode::kFormat) mode_ = Mode::kEditor;
    if (tab != tab_) LeaveNote();
    Activate(*tab);
    ShowTab();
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
    status_ = Tr("No closed tab to reopen");
  }

  // Makes the panes of an arrangement and opens their notes.
  void Build(Pane& pane, const PaneLayout& layout, bool keep) {
    pane.kind = layout.kind;
    pane.share = layout.share;
    if (layout.kind != PaneLayout::Kind::kTabs) {
      pane.first = std::make_unique<Pane>();
      pane.second = std::make_unique<Pane>();
      pane.first->parent = pane.second->parent = &pane;
      Build(*pane.first, layout.parts.at(0), keep);
      Build(*pane.second, layout.parts.at(1), keep);
      return;
    }
    for (const auto& id : layout.notes) {
      // One that cannot be read must not keep the others closed.
      Guard([&] {
        if (TabOf(id) != nullptr) return;
        pane_ = &pane;
        OpenTab(id);
        if (auto* tab = TabOf(id)) tab->kept = keep;
      });
    }
    for (const auto& tab : pane.tabs) {
      if (tab->session.Id() == layout.shown) pane.shown = tab.get();
    }
  }

  void Restore() {
    const Session session = LoadSession(workspace_.Root());
    Build(*root_, session.layout, OpenNotes(session.layout).size() > 1);
    // Notes may be gone.
    pane_ = Leaves(*root_).front();
    for (auto* pane : Leaves(*root_)) Tidy(*pane);
    auto* tab = TabOf(session.focused);
    if (tab == nullptr) tab = Leaves(*root_).front()->shown;
    if (tab != nullptr) Activate(*tab);
    if (!tab_->session.Id().empty()) chosen_ = {tab_->session.Id(), false};
  }

  // Stores the open notes, if they are not what is stored already.
  void Remember() {
    Session after;
    after.layout =
        Describe(*root_, AllTabs().size() == 1).value_or(PaneLayout());
    const auto notes = OpenNotes(after.layout);
    after.focused = tab_->session.Id();
    if (std::find(notes.begin(), notes.end(), after.focused) == notes.end()) {
      // The focus was on a preview, which is not remembered.
      const auto near = Describe(*pane_, /*previews=*/false);
      const PaneLayout* pane = near ? &*near : &after.layout;
      while (!pane->parts.empty()) pane = &pane->parts.front();
      after.focused = pane->shown;
    }
    if (after != LoadSession(workspace_.Root())) {
      SaveSession(workspace_.Root(), after);
    }
  }

  // The names of the open notes, by their identifiers.
  std::map<std::string, std::string> TabNames() const {
    std::vector<std::string> ids;
    for (const auto* pane : Leaves(*root_)) {
      for (const auto& tab : pane->tabs) ids.push_back(tab->session.Id());
    }
    const auto names = NamesApart(ids);
    std::map<std::string, std::string> named;
    for (std::size_t i = 0; i < ids.size(); ++i) named[ids[i]] = names[i];
    return named;
  }

  std::string TabLabel(const Tab& tab, const std::string& name,
                       bool shown) const {
    const bool dirty = &tab == tab_ && Dirty();
    return " " + ShortenName({Printable(name), {}}, kTabColumns).text +
           (dirty ? " ●" : "") + (shown ? " × " : " ");
  }

  Element TabsView(Pane& pane, const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto& tabs = pane.tabs;
    if (tabs.empty()) return text("");
    // The ends are left for the signs that there are more.
    const int room = box.x_max - box.x_min - 1;
    std::size_t shown = 0;
    while (tabs[shown].get() != pane.shown) ++shown;
    std::vector<int> widths;
    std::vector<std::string> labels;
    const auto names = TabNames();
    for (const auto& tab : tabs) {
      labels.push_back(
          TabLabel(*tab, names.at(tab->session.Id()), tab.get() == pane.shown));
      widths.push_back(string_width(labels.back()));
    }
    std::size_t& first = pane.first_tab;
    first = std::min(first, shown);
    const auto width = [&](std::size_t from, std::size_t to) {
      return std::accumulate(widths.begin() + static_cast<std::ptrdiff_t>(from),
                             widths.begin() + static_cast<std::ptrdiff_t>(to),
                             0);
    };
    while (first < shown && width(first, shown + 1) > room) ++first;
    while (first > 0 && width(first - 1, tabs.size()) <= room) --first;
    Elements row{text(first > 0 ? "‹" : " ") | color(Colours().muted)};
    int x = box.x_min + 1;
    for (std::size_t i = first; i < tabs.size(); ++i) {
      const int end = std::min(x + widths[i] - 1, box.x_max - 1);
      if (end - x < std::min(widths[i] - 1, 3)) break;
      const bool visible = i == shown;
      auto label = text(labels[i]) | size(WIDTH, EQUAL, end - x + 1);
      if (!tabs[i]->kept) label = label | italic;
      if (visible) {
        label = label | bold | Underlaid();
        pane.close_x = x + widths[i] - 2;
      }
      label = label | color(tabs[i].get() == tab_ ? Colours().accent
                            : visible             ? Colours().text
                                                  : Colours().muted);
      row.push_back(std::move(label));
      pane.tab_boxes.push_back({x, end, box.y_min, box.y_min});
      x = end + 1;
    }
    if (first + pane.tab_boxes.size() < tabs.size()) {
      row.push_back(filler());
      row.push_back(text("›") | color(Colours().muted));
    }
    return hbox(std::move(row));
  }

  // The tab drawn at a point, and its pane.
  std::pair<Pane*, Tab*> TabAt(int x, int y) {
    for (auto* pane : Leaves(*root_)) {
      for (std::size_t i = 0; i < pane->tab_boxes.size(); ++i) {
        if (pane->tab_boxes[i].Contain(x, y) &&
            pane->first_tab + i < pane->tabs.size()) {
          return {pane, pane->tabs[pane->first_tab + i].get()};
        }
      }
    }
    return {nullptr, nullptr};
  }

  Pane* PaneAt(int x, int y) {
    for (auto* pane : Leaves(*root_)) {
      if (pane->box.Contain(x, y)) return pane;
    }
    return nullptr;
  }

  // The split whose line is at a point.
  static Pane* BarAt(Pane& pane, int x, int y) {
    if (pane.kind == PaneLayout::Kind::kTabs) return nullptr;
    if (pane.bar.Contain(x, y)) return &pane;
    auto* found = BarAt(*pane.first, x, y);
    return found != nullptr ? found : BarAt(*pane.second, x, y);
  }

  // Forgets where things were drawn, as not all of them may be again.
  static void Undraw(Pane& pane) {
    pane.box = pane.bar = {0, -1, 0, -1};
    pane.tab_boxes.clear();
    pane.close_x = -1;
    for (const auto& tab : pane.tabs) tab->view_box = {0, -1, 0, -1};
    if (pane.first) Undraw(*pane.first);
    if (pane.second) Undraw(*pane.second);
  }

  Element PaneView(Pane& pane, const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const auto part = [this](Pane& of) {
      return std::make_shared<Placed>([this, &of](const Box& its) {
        return PaneView(of, its);
      });
    };
    pane.box = box;
    if (pane.kind == PaneLayout::Kind::kTabs) {
      return vbox({std::make_shared<Placed>([this, &pane](const Box& row) {
                     return TabsView(pane, row);
                   }) | size(HEIGHT, EQUAL, 1),
                   separator(), BodyView(pane) | flex});
    }
    const bool columns = pane.kind == PaneLayout::Kind::kColumns;
    const int length = columns ? box.x_max - box.x_min : box.y_max - box.y_min;
    const auto first = FirstPart(pane, length);
    if (!first)
      return part(Holds(*pane.second, *pane_) ? *pane.second : *pane.first);
    pane.bar = box;
    if (columns) {
      pane.bar.x_min = pane.bar.x_max = box.x_min + *first;
      return hbox({part(*pane.first) | size(WIDTH, EQUAL, *first), separator(),
                   part(*pane.second) | flex});
    }
    pane.bar.y_min = pane.bar.y_max = box.y_min + *first;
    return vbox({part(*pane.first) | size(HEIGHT, EQUAL, *first), separator(),
                 part(*pane.second) | flex});
  }

  Element BodyView(Pane& pane) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const bool focused = &pane == pane_;
    if (focused && mode_ == Mode::kAbout) return AboutView();
    if (focused && mode_ == Mode::kTrouble) return TroubleView();
    if (pane.shown == nullptr) {
      if (offers_setup_) {
        return mode_ == Mode::kSetup ? text("") : WelcomeView();
      }
      return text(entries_.empty() ? Tr("Press n to write your first note")
                                   : Tr("Select a note to read it")) |
             color(Colours().muted) | center;
    }
    Tab& tab = *pane.shown;
    if (focused && mode_ == Mode::kLinks) return LinksView();
    if (focused && mode_ == Mode::kDiagram) {
      return std::make_shared<Placed>([this](const Box& box) {
        return DiagramView(box);
      });
    }
    const auto count = OtherVersions(tab.session.Id()) + 1;
    if (count == 1) return NoteView(tab);
    return vbox({text(" " + TellVersions(count)) | color(Colours().warning),
                 text(" " + (Editing() && focused
                                 ? Tr("F1 has what to do with them")
                                 : Tr("x see the other one  X keep this "
                                      "one"))) |
                     color(Colours().muted),
                 NoteView(tab) | flex});
  }

  // How many others there are, as last listed.
  std::size_t OtherVersions(const std::string& id) const {
    const auto at = versions_.find(id);
    return at == versions_.end() ? 0 : at->second - 1;
  }

  Element NoteView(Tab& tab) {
    using ftxui::Box;
    if (Reading(tab)) {
      return std::make_shared<Placed>([this, &tab](const Box& box) {
        return PreviewView(tab, box.x_max - box.x_min + 1);
      });
    }
    if (!tab.beside) return tab.editor->Render();
    return std::make_shared<Placed>([this, &tab](const Box& box) {
      return BesideView(tab, box);
    });
  }

  // Whether a tab shows only its rendered note.
  bool Reading(const Tab& tab) const {
    return preview_ && !tab.beside && !(&tab == tab_ && Editing());
  }

  // The source and the rendered note, side by side if that fits.
  Element BesideView(Tab& tab, const ftxui::Box& box) {
    using namespace ftxui;  // NOLINT(google-build-using-namespace)
    const int columns = box.x_max - box.x_min;
    const int rows = box.y_max - box.y_min;
    // Drawn after the source, whose place it follows.
    auto side = std::make_shared<Placed>([this, &tab](const Box& place) {
      return RenderedView(tab, place.x_max - place.x_min + 1) |
             focusPositionRelative(0, tab.editor->Progress()) | yframe |
             reflect(tab.view_box);
    });
    if (columns >= 2 * kBesideColumns) {
      return hbox({tab.editor->Render() | size(WIDTH, EQUAL, columns / 2),
                   separator(), std::move(side) | flex});
    }
    if (rows < 2 * kBesideRows) return tab.editor->Render();
    return vbox({tab.editor->Render() | size(HEIGHT, EQUAL, rows / 2),
                 separator(), std::move(side) | flex});
  }

  // Only the rows, as for each key of a search.
  void List() {
    saved_.clear();
    const bool searching = Searching();
    auto listed = workspace_.Listed(searching ? query_ : std::string(),
                                    NoteOrderOf(settings_.sort).order);
    entries_ = std::move(listed.ids);
    dates_ = std::move(listed.dates);
    found_.clear();
    if (searching) {
      for (auto& row : SearchRows(workspace_, query_, entries_)) {
        ListRow shown;
        shown.path = std::move(row.id);
        shown.name = std::move(row.text.text);
        shown.depth = row.line > 0 ? 1 : 0;
        shown.folder = false;
        shown.line = row.line;
        shown.at = row.at;
        shown.marks = std::move(row.text.marks);
        shown.inside = std::move(row.folder);
        const auto several = versions_.find(shown.path);
        if (row.line == 0 && several != versions_.end()) {
          shown.versions = several->second;
        }
        found_.push_back(std::move(shown));
      }
    } else {
      before_.reset();
    }
    Arrange();
  }

  void Relist() {
    // What was found tells them too.
    if (Searching()) versions_ = CountVersions(workspace_.Tree());
    List();
    if (!Searching()) versions_ = CountVersions(entries_);
    RefreshBoard();
    for (auto* tab : AllTabs()) MarkMissing(*tab);
  }

  // Links to notes that do not exist look different.
  void MarkMissing(Tab& tab) {
    auto missing =
        workspace_.MissingLinks(tab.session.Id(), tab.editor->Text());
    if (tab.missing == missing) return;
    tab.missing = std::move(missing);
    tab.editor->SetMissing(tab.missing);
    markdown::MarkMissing(tab.blocks, tab.missing);
  }

  // Only called while the note is saved, so reopening cannot lose edits.
  void Reload() {
    Relist();
    if (std::exchange(strayed_, false) && !chosen_.folder) {
      return Open(chosen_.path, /*glance=*/true);
    }
    if (!tab_->session.Refresh()) return;
    if (tab_->session.Id().empty()) {
      Drop(*tab_);
    } else {
      LoadAgain(*tab_);
    }
  }

  void Move(int delta) {
    const auto row = static_cast<std::ptrdiff_t>(selected_) + delta;
    if (row < 0 || row >= std::ssize(rows_)) return;
    selected_ = static_cast<std::size_t>(row);
    chosen_ = {rows_[selected_].path, rows_[selected_].folder,
               rows_[selected_].line};
    list_follow_ = true;
    const auto box = tab_->view_box;
    const bool other = chosen_.path != tab_->session.Id();
    if (!chosen_.folder && other) Open(chosen_.path, /*glance=*/true);
    if (!Searching()) return;
    tab_->view_box = box;
    const auto at = FoundAt();
    if (at && !other) LeaveFor(*at, /*glance=*/true);
    GoToFound(at);
  }

  template <typename Action>
  void Guard(Action action) {
    try {
      action();
    } catch (const std::exception& error) {
      status_ = failure_ = error.what();
    }
  }

  Workspace& workspace_;
  std::function<void()> quit_;
  TuiHost host_;
  Settings settings_;
  NoteVisits visits_;
  // Stands in when no note is open.
  std::unique_ptr<Tab> blank_;
  // All panes, the focused one and the tab it shows.
  std::unique_ptr<Pane> root_;
  Pane* pane_;
  Tab* tab_;
  std::vector<std::string> closed_;
  NoteHistory history_;
  // The split being resized.
  Pane* sizing_ = nullptr;
  // What is listed to insert, and the folder it is in.
  std::filesystem::path folder_;
  std::vector<FolderEntry> files_;
  std::optional<TypedCommand> typed_;
  // What `status_` says when something went wrong.
  std::string failure_;
  // That the note is not saved, until it is.
  std::string unsaved_;
  bool quit_done_ = false;
  // Whether the selection moved by itself, away from the note shown.
  bool strayed_ = false;
  std::size_t option_ = 0;
  // Set while a server is being set up or shared.
  std::shared_ptr<sync::ServerSetup> server_;
  std::shared_ptr<SetupPanel> panel_;
  std::shared_ptr<DevicesPanel> devices_;
  std::shared_ptr<TablePanel> table_;
  // The task that is open in its place, and its note.
  std::shared_ptr<TaskPanel> task_;
  std::string open_in_;
  ftxui::Box task_box_{0, -1, 0, -1};
  std::unique_ptr<TrashPanel> trash_;
  // The deletion that was just made, until another key is pressed.
  std::string gone_;
  // The note that following a link has just made, and where the link is.
  std::string made_;
  std::string made_from_;
  // What was just moved to a folder, to move it back.
  std::optional<FolderMove> last_move_;
  // Notes that went to the trash together, for the next key.
  std::vector<std::string> last_gone_;
  // Those that several keys act on. All of them are in the list.
  std::set<std::string> marked_;
  // Those that wait for a folder.
  std::vector<std::string> moving_;
  // The days being typed in the settings.
  int typed_days_ = 0;
  // The whole screen, when it was last drawn.
  ftxui::Box screen_box_{0, 79, 0, 23};
  // Where the selected row of a list was drawn, for the cursor.
  ftxui::Box cursor_box_{0, 0, -1, -1};
  // Whether a new folder may be connected, and which choice is selected.
  bool offers_setup_ = false;
  std::size_t welcome_ = 0;
  // The one that was looked at, to use it if it is accepted again.
  std::filesystem::path looked_at_;
  ftxui::Box welcome_boxes_[std::size(kWelcome)];
  ftxui::Component search_;
  ftxui::Component name_;
  ftxui::Component find_;
  ftxui::Component with_;
  ftxui::Component palette_;
  // The fields of the form for a date, and its state.
  ftxui::Component when_;
  ftxui::Component hour_;
  std::string when_text_;
  std::string hour_text_;
  std::optional<DatePicker> picker_;
  ftxui::Box date_box_{0, -1, 0, -1};
  ftxui::Box hour_box_{0, -1, 0, -1};
  std::array<ftxui::Box, kUsualTimes.size()> time_boxes_;
  std::vector<ftxui::Box> remind_boxes_;
  // The reminder being added: its number, units and button.
  ftxui::Box count_box_;
  std::array<ftxui::Box, 4> unit_boxes_;
  ftxui::Box add_box_;
  // Whether the next digit begins another number.
  bool count_fresh_ = true;
  ftxui::Box set_box_{0, -1, 0, -1};
  std::deque<ftxui::Box> choice_boxes_;
  ftxui::Box month_boxes_[2];
  ftxui::Box state_box_;
  sync::Trouble trouble_;
  ftxui::Box day_boxes_[kCalendarDays];
  // What is due, on which day, and the selected row and the first one drawn.
  TasksView board_{workspace_};
  Day day_;
  std::size_t board_at_ = 0;
  std::size_t board_top_ = 0;
  // Just past the dates, from the left of the view.
  int when_column_ = 0;
  ftxui::Box board_box_{0, -1, 0, -1};
  // The row that opens it.
  // Home, Notes and Tasks, in the first row.
  ftxui::Box places_[3] = {{0, -1, 0, -1}, {0, -1, 0, -1}, {0, -1, 0, -1}};
  // The lists of tasks, and which one each row is.
  ftxui::Box entries_box_{0, -1, 0, -1};
  std::vector<std::optional<std::size_t>> entry_rows_;
  ftxui::Component empty_;
  // What is typed in the palette, the notes it looks in and what it offers.
  std::string wanted_;
  std::optional<Finder> finder_;
  // What the palette shows beside the list.
  std::pair<std::string, std::optional<std::size_t>> peeked_;
  std::vector<markdown::Block> peek_blocks_;
  PreviewTargets peek_targets_;
  Diagrams diagrams_;
  // The diagrams of the note, while shown one at a time.
  // What is shown whole, one at a time.
  std::vector<WholeFigure> figures_;
  std::size_t diagram_ = 0;
  int diagram_x_ = 0;
  int diagram_y_ = 0;
  int diagram_rows_ = 0;
  std::vector<Offer> offers_;
  std::size_t offered_ = 0;
  std::size_t offers_top_ = 0;
  // After the last one in sight.
  std::size_t offers_end_ = 0;
  std::vector<Menu> menus_;
  std::size_t menu_ = 0;
  std::size_t menu_row_ = 0;
  // First row on the screen.
  std::size_t menu_top_ = 0;
  // What opens the menus, their names, the open one and its rows.
  ftxui::Box menu_word_{0, -1, 0, -1};
  std::deque<ftxui::Box> menu_names_;
  ftxui::Box menu_box_{0, -1, 0, -1};
  ftxui::Box menu_rows_{0, -1, 0, -1};
  ftxui::Box offers_box_{0, -1, 0, -1};
  ftxui::Box palette_box_{0, -1, 0, -1};
  // Notes and empty folders, and the rows made of them.
  std::vector<std::string> entries_;
  // When they changed, if that is their order.
  NoteDates dates_;
  // The note that took its place last by being saved.
  std::string saved_;
  std::vector<ListRow> rows_;
  // What was found, if something is searched.
  std::vector<ListRow> found_;
  // The folders before searching: what was selected and open, and the first row
  // in sight.
  struct Before {
    Item chosen;
    std::string open;
    std::size_t top = 0;
  };
  std::optional<Before> before_;
  // How many each note has, if several.
  std::map<std::string, std::size_t> versions_;
  // Whether what is asked is about keeping a version, not the trash.
  bool keeping_ = false;
  std::set<std::string> collapsed_ = FoldedFolders(workspace_.Root());
  Item chosen_;
  // What is being renamed or trashed.
  Item target_;
  std::size_t target_notes_ = 0;
  Naming naming_ = Naming::kNote;
  // The file that was said to exist, which can then be replaced.
  std::filesystem::path replaced_;
  // Once something is exported.
  std::unique_ptr<pdf::Exporter> exporter_;
  pdf::Profile profile_ = pdf::Profile::kPage;
  Mode back_ = Mode::kList;
  // What is dragged in the list, and the folder that would receive it.
  std::optional<Item> grabbed_;
  std::optional<std::string> drop_;
  std::optional<Landing> landing_;
  int grabbed_x_ = 0;
  int grabbed_y_ = 0;
  bool grabbed_twice_ = false;
  // Whether it is a tab, which cannot go to a folder.
  bool grabbed_tab_ = false;
  bool moved_ = false;
  std::size_t list_top_ = 0;
  // Whether the list shows the selected note, until the wheel is turned.
  bool list_follow_ = true;
  // Where things were last drawn, to tell what is clicked.
  ftxui::Box list_box_{0, -1, 0, -1};
  std::deque<ftxui::Box> link_boxes_;
  ftxui::Box format_boxes_[std::size(kFormats) + 2];
  std::chrono::steady_clock::time_point clicked_;
  int clicked_x_ = 0;
  int clicked_y_ = 0;
  bool dragging_ = false;
  std::vector<LinkRow> links_;
  std::size_t link_ = 0;
  std::size_t selected_ = 0;
  Mode mode_ = Mode::kList;
  std::string needle_;
  std::string replacement_;
  bool replacing_ = false;
  // Whether what replaces it is being typed.
  bool writing_ = false;
  std::string query_;
  std::string name_text_;
  std::string status_;
  // Stays until dismissed, unlike the status.
  std::string notice_;
  // Deletions that the notice is about, and those not looked at yet.
  std::vector<std::string> taken_;
  std::vector<sync::Removal> removals_;
  int line_cursor_ = 0;
  bool quit_armed_ = false;
  // Text being pasted, while it arrives.
  std::optional<std::string> pasted_;
  std::string counted_;
  std::size_t words_ = 0;
  SavingPause saving_pause_;
  bool preview_ = false;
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
