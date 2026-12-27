#include "desktop/top_row.h"

#include <wx/image.h>
#include <wx/menu.h>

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

#ifdef __WXGTK__

struct TopRow::Parts {
  wxFrame* frame;
  std::vector<Button> buttons;
  std::vector<bool> on;
  GtkWidget* menus = nullptr;
  // Where wxWidgets had the menus, and looks for them.
  GtkWidget* before = nullptr;
  GtkWidget* row = nullptr;
  GtkWidget* logo = nullptr;
  GtkWidget* name = nullptr;
  std::vector<GtkWidget*> pressed;
  // Those of the window, when the row is its title bar.
  std::vector<std::pair<GtkWidget*, Icon>> window;
  gulong state = 0;

  // Adds the buttons of the window on one side.
  void AddWindowButtons(const std::vector<Icon>& icons);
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

GtkWidget* AddButton(GtkWidget* row, const wxString& hint) {
  auto* widget = gtk_button_new();
  gtk_button_set_image(GTK_BUTTON(widget), gtk_image_new());
  // The keyboard stays in the note.
  gtk_widget_set_can_focus(widget, FALSE);
  gtk_widget_set_valign(widget, GTK_ALIGN_CENTER);
  gtk_widget_set_tooltip_text(widget, hint.utf8_str());
  gtk_box_pack_start(GTK_BOX(row), widget, FALSE, FALSE, 0);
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

void TopRow::Parts::AddWindowButtons(const std::vector<Icon>& icons) {
  for (const Icon icon : icons) {
    auto* widget = AddButton(row, Hint(icon));
    g_signal_connect(widget, "clicked",
                     G_CALLBACK(icon == Icon::kMinimize   ? Minimize
                                : icon == Icon::kMaximize ? Maximize
                                                          : Close),
                     frame->GetHandle());
    window.emplace_back(widget, icon);
  }
}

bool TopRow::FitsTitleBar() {
  // How GTK is told to leave the title bar to the desktop.
  const char* own = std::getenv("GTK_CSD");
  return own == nullptr || std::string_view(own) != "0";
}

TopRow::TopRow(wxFrame* frame, std::vector<Button> buttons, bool in_title_bar)
    : parts_(std::make_unique<Parts>()) {
  Parts& parts = *parts_;
  parts.frame = frame;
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
  parts.name = gtk_label_new("");
  gtk_label_set_ellipsize(GTK_LABEL(parts.name), PANGO_ELLIPSIZE_MIDDLE);
  gtk_box_pack_start(GTK_BOX(parts.row), parts.name, TRUE, TRUE, 0);
  for (Button& button : parts.buttons) {
    auto* widget = AddButton(parts.row, button.hint);
    const auto click = [](GtkButton*, gpointer data) {
      static_cast<Button*>(data)->run();
    };
    g_signal_connect(
        widget, "clicked",
        G_CALLBACK(static_cast<void (*)(GtkButton*, gpointer)>(click)),
        &button);
    parts.pressed.push_back(widget);
  }
  parts.AddWindowButtons(sides[1]);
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

void TopRow::SetName(const wxString& name) {
  gtk_label_set_text(GTK_LABEL(parts_->name), name.utf8_str());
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

struct TopRow::Parts {};

bool TopRow::FitsTitleBar() {
  return false;
}

TopRow::TopRow(wxFrame*, std::vector<Button>, bool) {}

TopRow::~TopRow() = default;

void TopRow::SetName(const wxString&) {}

void TopRow::SetOn(std::size_t, bool) {}

void TopRow::Restyle() {}

void MatchTitleBar(wxDialog*) {}

#endif

}  // namespace mandua::gui
