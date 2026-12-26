#include "desktop/theme.h"

#include <wx/string.h>

#include <cmath>
#include <cstdint>
#include <string>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include "mandua/theme.h"

namespace mandua::gui {
namespace {

Theme theme;
double scale = 1.0;

wxColour Rgb(std::uint32_t value) {
  return wxColour(static_cast<unsigned char>(value >> 16),
                  static_cast<unsigned char>(value >> 8),
                  static_cast<unsigned char>(value));
}

#ifdef __WXGTK__
void ApplyGtkStyle(bool light) {
  const auto css = [](const wxColour& colour) {
    return colour.GetAsString(wxC2S_HTML_SYNTAX).ToStdString();
  };
  const std::string points = std::to_string(std::lround(10 * scale));
  const auto pixels = [](double length) {
    return std::to_string(std::lround(length * scale)) + "px";
  };
  const std::string style =
      "window, dialog { background-color: " + css(theme.sidebar) +
      "; color: " + css(theme.text) +
      "; }\n"
      "tooltip, messagedialog, filechooser { font-size: " +
      points +
      "pt; }\n"
      "check, radio { min-width: " +
      pixels(14) + "; min-height: " + pixels(14) +
      "; }\n"
      "entry, spinbutton {\n"
      "  background-image: none; background-color: " +
      css(theme.raised) + "; color: " + css(theme.text) +
      ";\n  border: 1px solid " + css(theme.border) +
      "; border-radius: 8px; box-shadow: none;\n"
      "  min-height: " +
      pixels(30) + "; caret-color: " + css(theme.accent) +
      ";\n}\n"
      "entry { padding: 0 10px; }\n"
      "check:checked, radio:checked, check:indeterminate {\n"
      "  background-image: none; background-color: " +
      css(theme.accent) + "; border-color: " + css(theme.accent) +
      "; color: " + css(theme.surface) +
      ";\n}\n"
      "selection, entry selection { background-color: " +
      css(theme.selection) + "; color: " + css(theme.bright) +
      "; }\n"
      "treeview.view { background-color: " +
      css(theme.raised) + "; color: " + css(theme.text) +
      "; }\n"
      "treeview.view:selected { background-color: " +
      css(theme.selection) + "; color: " + css(theme.bright) +
      "; }\n"
      "button {\n"
      "  background-image: none; background-color: " +
      css(theme.raised) + "; color: " + css(theme.text) +
      ";\n  border: 1px solid " + css(theme.border) +
      "; box-shadow: none; text-shadow: none;\n}\n"
      "button:hover { background-color: " +
      css(theme.selection) + "; color: " + css(theme.bright) +
      "; }\n"
      "button:focus { border-color: " +
      css(theme.accent) +
      "; outline: none; }\n"
      "button:disabled { color: " +
      css(theme.muted) +
      "; }\n"
      "button.default, button.suggested-action { background-color: " +
      css(theme.accent) + "; color: " + css(theme.surface) +
      "; }\n"
      "spinbutton button, combobox entry button { background-color: "
      "transparent; border-color: transparent; }\n"
      "entry:focus, spinbutton:focus-within { border-color: " +
      css(theme.accent) +
      "; }\n"
      "menubar, menu { background-color: " +
      css(theme.sidebar) + "; color: " + css(theme.text) +
      "; font-size: " + points +
      "pt; }\n"
      "menubar { border-bottom: 1px solid " +
      css(theme.border) +
      "; }\n"
      "menu { border: 1px solid " +
      css(theme.border) +
      "; padding: 4px 0; }\n"
      "menuitem { padding: 4px 10px; }\n"
      "menuitem:hover { background-color: " +
      css(theme.selection) + "; color: " + css(theme.bright) +
      "; }\n"
      "scrollbar, scrollbar trough { background-color: transparent; "
      "border: none; }\n"
      "scrollbar slider {\n"
      "  background-color: " +
      css(theme.border) +
      "; border: 2px solid transparent;\n"
      "  border-radius: 8px; min-width: 6px; min-height: 40px;\n}\n";

  static GtkCssProvider* provider = nullptr;
  if (provider == nullptr) {
    provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  }
  // Ours is drawn over this one, so that it looks the same everywhere.
  g_object_set(gtk_settings_get_default(), "gtk-theme-name", "Adwaita",
               "gtk-application-prefer-dark-theme", light ? FALSE : TRUE,
               nullptr);
  gtk_css_provider_load_from_data(provider, style.c_str(), -1, nullptr);
}
#endif

}  // namespace

const Theme& Colours() {
  return theme;
}

void ApplyTheme(const Settings& settings) {
  const bool light = settings.light_theme;
  const auto from = ColoursOf(settings);
  theme = {Rgb(from.sidebar), Rgb(from.surface), Rgb(from.raised),
           Rgb(from.border),  Rgb(from.text),    Rgb(from.bright),
           Rgb(from.muted),   Rgb(from.accent),  Rgb(from.selection),
           Rgb(from.warning), Rgb(from.good),    Rgb(from.code)};
  scale = std::pow(1.1, settings.zoom);
#ifdef __WXGTK__
  ApplyGtkStyle(light);
#endif
}

wxFont UiFont(double points, wxFontWeight weight) {
  return wxFont(wxFontInfo(points * scale).FaceName("Inter").Weight(weight));
}

wxString Percentage(int zoom) {
  return wxString::Format("%ld%%", std::lround(100 * std::pow(1.1, zoom)));
}

int Px(const wxWindow* window, int dip) {
  return window->FromDIP(static_cast<int>(std::lround(dip * scale)));
}

int Dip(const wxWindow* window, int pixels) {
  return static_cast<int>(std::lround(window->ToDIP(pixels) / scale));
}

}  // namespace mandua::gui
