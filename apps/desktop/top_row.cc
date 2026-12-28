#include "desktop/top_row.h"

#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/image.h>
#include <wx/menu.h>
#include <wx/sizer.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include "desktop/language.h"
#include "desktop/logo.h"
#include "desktop/theme.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace mandua::gui {

void FitDialog(wxDialog* dialog) {
  // Those that it had for other contents would stay.
  dialog->SetMinSize(wxDefaultSize);
  dialog->SetMaxSize(wxDefaultSize);
  dialog->Layout();
  dialog->GetSizer()->SetSizeHints(dialog);
  // Only when it is on the screen is it known what the title bar takes.
  dialog->CallAfter([dialog] {
    const wxSize wanted = dialog->GetSizer()->CalcMin();
    const wxSize given = dialog->GetClientSize();
    if (given.x >= wanted.x && given.y >= wanted.y) return;
    dialog->SetClientSize(std::max(given.x, wanted.x),
                          std::max(given.y, wanted.y));
    dialog->Layout();
  });
}

#ifdef __WXGTK__

struct TopRow::Parts {
  wxFrame* frame;
  std::vector<Place> places;
  std::vector<Button> buttons;
  std::vector<bool> on;
  GtkWidget* menus = nullptr;
  // Where wxWidgets had the menus, and looks for them.
  GtkWidget* before = nullptr;
  GtkWidget* row = nullptr;
  GtkWidget* logo = nullptr;
  // The places: each a button with a picture, a name and a number.
  struct Choice {
    GtkWidget* button = nullptr;
    GtkWidget* picture = nullptr;
    GtkWidget* name = nullptr;
    GtkWidget* count = nullptr;
  };
  GtkWidget* middle = nullptr;
  std::vector<Choice> choices;
  std::size_t place = 0;
  // Room that everything takes with the names.
  int whole = 0;
  std::vector<GtkWidget*> pressed;
  // Those of the window, when the row is its title bar.
  std::vector<std::pair<GtkWidget*, Icon>> window;
  gulong state = 0;

  void AddPlaces();
  // Adds the buttons of the window on one side.
  void AddWindowButtons(const std::vector<Icon>& icons, bool last = false);
};

namespace {

void SetPicture(GtkWidget* image, const wxBitmap& picture) {
  auto* surface = gdk_cairo_surface_create_from_pixbuf(
      picture.GetPixbuf(), static_cast<int>(picture.GetScaleFactor()), nullptr);
  gtk_image_set_from_surface(GTK_IMAGE(image), surface);
  cairo_surface_destroy(surface);
}

void MoveTo(GtkWidget* widget, GtkWidget* from, GtkWidget* to) {
  g_object_ref(widget);
  gtk_container_remove(GTK_CONTAINER(from), widget);
  gtk_box_pack_start(GTK_BOX(to), widget, FALSE, FALSE, 0);
  g_object_unref(widget);
}

// The buttons of the window that the desktop wants, on the left and the right.
std::array<std::vector<Icon>, 2> WindowButtons() {
  gchar* set = nullptr;
  g_object_get(gtk_settings_get_default(), "gtk-decoration-layout", &set,
               nullptr);
  const std::string layout = set != nullptr ? set : ":minimize,maximize,close";
  g_free(set);
  std::array<std::vector<Icon>, 2> sides;
  std::size_t side = 0;
  std::string name;
  const auto add = [&] {
    if (name == "minimize") sides[side].push_back(Icon::kMinimize);
    if (name == "maximize") sides[side].push_back(Icon::kMaximize);
    if (name == "close") sides[side].push_back(Icon::kClose);
    name.clear();
  };
  for (const char c : layout) {
    if (c != ',' && c != ':') {
      name += c;
      continue;
    }
    add();
    if (c == ':') side = 1;
  }
  add();
  return sides;
}

wxString Hint(Icon icon) {
  if (icon == Icon::kMinimize) return Tr("Minimize");
  if (icon == Icon::kMaximize) return Tr("Maximize");
  return Tr("Close");
}

GtkWidget* AddButton(GtkWidget* row, const wxString& hint, bool last = false) {
  auto* widget = gtk_button_new();
  gtk_button_set_image(GTK_BUTTON(widget), gtk_image_new());
  // The keyboard stays in the note.
  gtk_widget_set_can_focus(widget, FALSE);
  gtk_widget_set_valign(widget, GTK_ALIGN_CENTER);
  gtk_widget_set_tooltip_text(widget, hint.utf8_str());
  (last ? gtk_box_pack_end : gtk_box_pack_start)(GTK_BOX(row), widget, FALSE,
                                                 FALSE, 0);
  return widget;
}

void Minimize(GtkWidget*, gpointer window) {
  gtk_window_iconify(GTK_WINDOW(window));
}

void Maximize(GtkWidget*, gpointer window) {
  gtk_window_is_maximized(GTK_WINDOW(window))
      ? gtk_window_unmaximize(GTK_WINDOW(window))
      : gtk_window_maximize(GTK_WINDOW(window));
}

void Close(GtkWidget*, gpointer window) {
  gtk_window_close(GTK_WINDOW(window));
}

}  // namespace

void TopRow::Parts::AddWindowButtons(const std::vector<Icon>& icons,
                                     bool last) {
  for (const Icon icon : icons) {
    auto* widget = AddButton(row, Hint(icon), last);
    g_signal_connect(widget, "clicked",
                     G_CALLBACK(icon == Icon::kMinimize   ? Minimize
                                : icon == Icon::kMaximize ? Maximize
                                                          : Close),
                     frame->GetHandle());
    window.emplace_back(widget, icon);
  }
}

void TopRow::Parts::AddPlaces() {
  middle = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(middle),
                              "mandua-places");
  gtk_widget_set_valign(middle, GTK_ALIGN_CENTER);
  for (Place& one : places) {
    Choice choice;
    choice.button = gtk_button_new();
    auto* inside = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    choice.picture = gtk_image_new();
    choice.name = gtk_label_new(one.name.utf8_str());
    choice.count = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(choice.count),
                                "count");
    for (auto* widget : {choice.picture, choice.name, choice.count}) {
      gtk_box_pack_start(GTK_BOX(inside), widget, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(choice.button), inside);
    // The keyboard stays in the note.
    gtk_widget_set_can_focus(choice.button, FALSE);
    gtk_widget_set_tooltip_text(choice.button, one.hint.utf8_str());
    const auto click = [](GtkButton*, gpointer data) {
      static_cast<Place*>(data)->run();
    };
    g_signal_connect(
        choice.button, "clicked",
        G_CALLBACK(static_cast<void (*)(GtkButton*, gpointer)>(click)), &one);
    gtk_box_pack_start(GTK_BOX(middle), choice.button, FALSE, FALSE, 0);
    choices.push_back(choice);
  }
  gtk_box_set_center_widget(GTK_BOX(row), middle);
}

bool TopRow::FitsTitleBar() {
  // How GTK is told to leave the title bar to the desktop.
  const char* own = std::getenv("GTK_CSD");
  return own == nullptr || std::string_view(own) != "0";
}

TopRow::TopRow(wxFrame* frame, std::vector<Place> places,
               std::vector<Button> buttons, bool in_title_bar)
    : parts_(std::make_unique<Parts>()) {
  Parts& parts = *parts_;
  parts.frame = frame;
  parts.places = std::move(places);
  parts.buttons = std::move(buttons);
  parts.on.resize(parts.buttons.size());
  parts.menus = frame->GetMenuBar()->m_widget;
  parts.before = gtk_widget_get_parent(parts.menus);
  parts.row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  // GTK has classes of its own, such as "top".
  gtk_style_context_add_class(gtk_widget_get_style_context(parts.row),
                              "mandua-row");
  std::array<std::vector<Icon>, 2> sides;
  if (in_title_bar) sides = WindowButtons();
  parts.AddWindowButtons(sides[0]);
  parts.logo = gtk_image_new();
  gtk_box_pack_start(GTK_BOX(parts.row), parts.logo, FALSE, FALSE, 0);
  MoveTo(parts.menus, parts.before, parts.row);
  parts.AddPlaces();
  // From the right end.
  if (in_title_bar) {
    std::reverse(sides[1].begin(), sides[1].end());
    parts.AddWindowButtons(sides[1], /*last=*/true);
  }
  for (std::size_t i = parts.buttons.size(); i-- > 0;) {
    Button& button = parts.buttons[i];
    auto* widget = AddButton(parts.row, button.hint, /*last=*/true);
    const auto click = [](GtkButton*, gpointer data) {
      static_cast<Button*>(data)->run();
    };
    g_signal_connect(
        widget, "clicked",
        G_CALLBACK(static_cast<void (*)(GtkButton*, gpointer)>(click)),
        &button);
    parts.pressed.insert(parts.pressed.begin(), widget);
  }
  if (in_title_bar) {
    // Without the buttons of GTK, whose icons take long to load.
    auto* bar = gtk_header_bar_new();
    // As wide as there is room for.
    gtk_widget_set_hexpand(parts.row, TRUE);
    gtk_header_bar_set_custom_title(GTK_HEADER_BAR(bar), parts.row);
    auto* window = static_cast<GtkWidget*>(frame->GetHandle());
    gtk_window_set_titlebar(GTK_WINDOW(window), bar);
    // wxWidgets realizes the window before GTK gives it a size, and GTK takes
    // the borders of the title bar off that size.
    const wxSize size = frame->GetSize();
    GtkAllocation area = {0, 0, size.x, size.y};
    gtk_widget_set_allocation(window, &area);
    gtk_widget_show_all(bar);
    // Its button shows what it would do.
    parts.state = g_signal_connect_swapped(
        window, "notify::is-maximized",
        G_CALLBACK(static_cast<void (*)(gpointer)>([](gpointer row) {
          static_cast<TopRow*>(row)->Restyle();
        })),
        this);
    return;
  }
  gtk_box_pack_start(GTK_BOX(parts.before), parts.row, FALSE, FALSE, 0);
  gtk_box_reorder_child(GTK_BOX(parts.before), parts.row, 0);
  gtk_widget_show_all(parts.row);
}

TopRow::~TopRow() {
  if (parts_->state != 0) {
    g_signal_handler_disconnect(parts_->frame->GetHandle(), parts_->state);
  }
  MoveTo(parts_->menus, parts_->row, parts_->before);
  gtk_widget_destroy(parts_->row);
}

wxWindow* TopRow::Window() const {
  return nullptr;
}

void TopRow::SetPlace(std::size_t index) {
  if (parts_->place == index) return;
  parts_->place = index;
  Restyle();
}

void TopRow::SetCount(std::size_t index, std::size_t count) {
  auto* label = GTK_LABEL(parts_->choices[index].count);
  const std::string text = count > 0 ? std::to_string(count) : "";
  if (text == gtk_label_get_text(label)) return;
  gtk_label_set_text(label, text.c_str());
  Restyle();
}

void TopRow::ShowButtons(bool show) {
  for (auto* widget : parts_->pressed) gtk_widget_set_visible(widget, show);
}

void TopRow::Fit() {
  const bool fits = parts_->frame->GetClientSize().GetWidth() >= parts_->whole;
  for (const auto& choice : parts_->choices) {
    if (gtk_widget_get_visible(choice.name) != fits) {
      gtk_widget_set_visible(choice.name, fits);
    }
  }
}

void TopRow::SetOn(std::size_t index, bool on) {
  if (parts_->on[index] == on) return;
  parts_->on[index] = on;
  Restyle();
}

void TopRow::Restyle() {
  const Parts& parts = *parts_;
  const Theme& colours = Colours();
  const double scale = parts.frame->GetContentScaleFactor();
  const int pixels = static_cast<int>(Px(parts.frame, 28) * scale);
  // The logo is three quarters as tall as its square, and at the top of it.
  const wxBitmap square = Logo(28).GetBitmap(wxSize(pixels, pixels));
  wxBitmap logo(square.ConvertToImage().GetSubImage(
      wxRect(0, 0, pixels, pixels * 3 / 4)));
  logo.SetScaleFactor(scale);
  SetPicture(parts.logo, logo);
  for (std::size_t i = 0; i < parts.pressed.size(); ++i) {
    auto* style = gtk_widget_get_style_context(parts.pressed[i]);
    parts.on[i] ? gtk_style_context_add_class(style, "on")
                : gtk_style_context_remove_class(style, "on");
    SetPicture(gtk_button_get_image(GTK_BUTTON(parts.pressed[i])),
               IconPicture(parts.frame, parts.buttons[i].icon,
                           parts.on[i] ? colours.bright : colours.muted));
  }
  for (std::size_t i = 0; i < parts.choices.size(); ++i) {
    const bool on = i == parts.place;
    const auto& choice = parts.choices[i];
    auto* style = gtk_widget_get_style_context(choice.button);
    on ? gtk_style_context_add_class(style, "on")
       : gtk_style_context_remove_class(style, "on");
    SetPicture(choice.picture,
               IconPicture(parts.frame, parts.places[i].icon,
                           on ? colours.accent : colours.muted));
    const char* count = gtk_label_get_text(GTK_LABEL(choice.count));
    gtk_widget_set_visible(choice.count, count[0] != '\0');
    gtk_widget_set_visible(choice.name, TRUE);
  }
  gtk_widget_get_preferred_width(parts.row, nullptr, &parts_->whole);
  Fit();
  const bool full =
      gtk_window_is_maximized(GTK_WINDOW(parts.frame->GetHandle()));
  for (const auto& [widget, icon] : parts.window) {
    const bool restores = full && icon == Icon::kMaximize;
    SetPicture(gtk_button_get_image(GTK_BUTTON(widget)),
               IconPicture(parts.frame, restores ? Icon::kRestore : icon,
                           colours.muted));
  }
}

void MatchTitleBar(wxDialog* dialog) {
  auto* behind = wxGetTopLevelParent(dialog->GetParent());
  if (behind == nullptr ||
      gtk_window_get_titlebar(GTK_WINDOW(behind->GetHandle())) == nullptr) {
    return;
  }
  auto* window = static_cast<GtkWidget*>(dialog->GetHandle());
  auto* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_style_context_add_class(gtk_widget_get_style_context(row), "mandua-row");
  gtk_widget_set_hexpand(row, TRUE);
  const auto sides = WindowButtons();
  const auto add_close = [&](const std::vector<Icon>& icons) {
    if (std::find(icons.begin(), icons.end(), Icon::kClose) == icons.end()) {
      return;
    }
    auto* close = AddButton(row, Hint(Icon::kClose));
    SetPicture(gtk_button_get_image(GTK_BUTTON(close)),
               IconPicture(dialog, Icon::kClose, Colours().muted));
    g_signal_connect(close, "clicked", G_CALLBACK(Close), window);
  };
  add_close(sides[0]);
  auto* name = gtk_label_new(dialog->GetTitle().utf8_str());
  gtk_box_pack_start(GTK_BOX(row), name, TRUE, TRUE, 0);
  add_close(sides[1]);
  auto* bar = gtk_header_bar_new();
  gtk_header_bar_set_custom_title(GTK_HEADER_BAR(bar), row);
  gtk_window_set_titlebar(GTK_WINDOW(window), bar);
  // Any size with room for it, until the dialog gets its own; see above.
  GtkAllocation area = {0, 0, 400, 300};
  gtk_widget_set_allocation(window, &area);
  gtk_widget_show_all(bar);
}

#else

// The places, drawn in a row below the menus.
struct TopRow::Parts {
  wxWindow* row = nullptr;
  std::vector<Place> places;
  std::vector<std::size_t> counts;
  std::size_t place = 0;

  // Where each of them is.
  std::vector<wxRect> Areas(wxDC& dc) const {
    std::vector<wxRect> areas;
    const int height = Px(row, 28);
    int left = 0;
    for (std::size_t i = 0; i < places.size(); ++i) {
      const int width = Px(row, 44) + dc.GetTextExtent(Label(i)).x;
      areas.emplace_back(left, Px(row, 4), width, height);
      left += width;
    }
    const int start = (row->GetClientSize().x - left) / 2;
    for (auto& area : areas) area.Offset(start, 0);
    return areas;
  }

  wxString Label(std::size_t i) const {
    if (counts[i] == 0) return places[i].name;
    return places[i].name + wxString::Format("  %zu", counts[i]);
  }

  void Paint() {
    wxAutoBufferedPaintDC dc(row);
    const Theme& colours = Colours();
    dc.SetBackground(wxBrush(colours.sidebar));
    dc.Clear();
    dc.SetFont(UiFont(10));
    const auto areas = Areas(dc);
    for (std::size_t i = 0; i < areas.size(); ++i) {
      const bool on = i == place;
      const wxRect& area = areas[i];
      if (on) {
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(colours.row));
        dc.DrawRoundedRectangle(area, Px(row, 6));
      }
      DrawIcon(dc, row, places[i].icon,
               {area.x + Px(row, 10), area.y, Px(row, 16), area.height},
               on ? colours.accent : colours.muted);
      dc.SetTextForeground(on ? colours.bright : colours.muted);
      dc.DrawText(Label(i), area.x + Px(row, 34),
                  area.y + (area.height - dc.GetCharHeight()) / 2);
    }
  }

  void Click(const wxPoint& point) {
    wxClientDC dc(row);
    dc.SetFont(UiFont(10));
    const auto areas = Areas(dc);
    for (std::size_t i = 0; i < areas.size(); ++i) {
      if (areas[i].Contains(point)) return places[i].run();
    }
  }
};

bool TopRow::FitsTitleBar() {
  return false;
}

TopRow::TopRow(wxFrame* frame, std::vector<Place> places, std::vector<Button>,
               bool)
    : parts_(std::make_unique<Parts>()) {
  parts_->places = std::move(places);
  parts_->counts.resize(parts_->places.size());
  auto* row = new wxWindow(frame, wxID_ANY);
  parts_->row = row;
  row->SetBackgroundStyle(wxBG_STYLE_PAINT);
  row->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    parts_->Paint();
  });
  row->Bind(wxEVT_SIZE, [row](wxSizeEvent& event) {
    row->Refresh();
    event.Skip();
  });
  row->Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    parts_->Click(event.GetPosition());
  });
}

TopRow::~TopRow() = default;

wxWindow* TopRow::Window() const {
  return parts_->row;
}

void TopRow::SetPlace(std::size_t index) {
  parts_->place = index;
  parts_->row->Refresh();
}

void TopRow::SetCount(std::size_t index, std::size_t count) {
  parts_->counts[index] = count;
  parts_->row->Refresh();
}

void TopRow::ShowButtons(bool) {}

void TopRow::Fit() {}

void TopRow::SetOn(std::size_t, bool) {}

void TopRow::Restyle() {
  parts_->row->SetMinSize(wxSize(-1, Px(parts_->row, 36)));
  parts_->row->Refresh();
}

void MatchTitleBar(wxDialog*) {}

#endif

}  // namespace mandua::gui
