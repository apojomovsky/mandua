#include "desktop/top_row.h"

#include <wx/image.h>
#include <wx/menu.h>

#include <cstddef>
#include <utility>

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

}  // namespace

TopRow::TopRow(wxFrame* frame, std::vector<Button> buttons)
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
  parts.logo = gtk_image_new();
  gtk_box_pack_start(GTK_BOX(parts.row), parts.logo, FALSE, FALSE, 0);
  MoveTo(parts.menus, parts.before, parts.row);
  parts.name = gtk_label_new("");
  gtk_label_set_ellipsize(GTK_LABEL(parts.name), PANGO_ELLIPSIZE_MIDDLE);
  gtk_box_pack_start(GTK_BOX(parts.row), parts.name, TRUE, TRUE, 0);
  for (Button& button : parts.buttons) {
    auto* widget = gtk_button_new();
    gtk_button_set_image(GTK_BUTTON(widget), gtk_image_new());
    // The keyboard stays in the note.
    gtk_widget_set_can_focus(widget, FALSE);
    gtk_widget_set_valign(widget, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(widget, button.hint.utf8_str());
    const auto click = [](GtkButton*, gpointer data) {
      static_cast<Button*>(data)->run();
    };
    g_signal_connect(
        widget, "clicked",
        G_CALLBACK(static_cast<void (*)(GtkButton*, gpointer)>(click)),
        &button);
    gtk_box_pack_start(GTK_BOX(parts.row), widget, FALSE, FALSE, 0);
    parts.pressed.push_back(widget);
  }
  gtk_box_pack_start(GTK_BOX(parts.before), parts.row, FALSE, FALSE, 0);
  gtk_box_reorder_child(GTK_BOX(parts.before), parts.row, 0);
  gtk_widget_show_all(parts.row);
}

TopRow::~TopRow() {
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
}

#else

struct TopRow::Parts {};

TopRow::TopRow(wxFrame*, std::vector<Button>) {}

TopRow::~TopRow() = default;

void TopRow::SetName(const wxString&) {}

void TopRow::SetOn(std::size_t, bool) {}

void TopRow::Restyle() {}

#endif

}  // namespace mandua::gui
