#include "gui/theme.h"

#include <wx/string.h>

#include <cmath>
#include <string>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace mandua::gui {
namespace {

Theme theme;
double scale = 1.0;

struct Accent {
  const char* name;
  unsigned long dark;
  unsigned long light;
  unsigned long dark_selection;
  unsigned long light_selection;
};

constexpr Accent kAccents[] = {
    {"violet", 0xa78bfa, 0x7048d8, 0x3a3357, 0xe4dcfb},
    {"blue", 0x6cb2ff, 0x1d6fd1, 0x26405c, 0xd6e8fc},
    {"green", 0x6fd39a, 0x1f8a55, 0x254736, 0xd5f0e0},
    {"orange", 0xf0a36b, 0xb95a14, 0x52382a, 0xfae2d0},
};

wxColour Rgb(unsigned long value) {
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
  g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme",
               light ? FALSE : TRUE, nullptr);
  gtk_css_provider_load_from_data(provider, style.c_str(), -1, nullptr);
}
#endif

}  // namespace

const Theme& Colours() {
  return theme;
}

void ApplyTheme(const Settings& settings) {
  const bool light = settings.light_theme;
  const Accent* accent = &kAccents[0];
  for (const auto& candidate : kAccents) {
    if (settings.accent == candidate.name) accent = &candidate;
  }
  if (light) {
    theme = {Rgb(0xf3f3f5), Rgb(0xffffff),      Rgb(0xe9e9ee),
             Rgb(0xdcdce3), Rgb(0x2e2e36),      Rgb(0x111116),
             Rgb(0x71717f), Rgb(accent->light), Rgb(accent->light_selection),
             Rgb(0xa45a00), Rgb(0x1f8a55),      Rgb(0x1d7a4f)};
  } else {
    theme = {Rgb(0x17171c), Rgb(0x1e1e24),     Rgb(0x25252e),
             Rgb(0x2c2c36), Rgb(0xd6d6de),     Rgb(0xf2f2f7),
             Rgb(0x808090), Rgb(accent->dark), Rgb(accent->dark_selection),
             Rgb(0xf5b869), Rgb(0x6fd39a),     Rgb(0x94d3a2)};
  }
  scale = std::pow(1.1, settings.zoom);
#ifdef __WXGTK__
  ApplyGtkStyle(light);
#endif
}

wxFont UiFont(double points, wxFontWeight weight) {
  return wxFont(wxFontInfo(points * scale).FaceName("Inter").Weight(weight));
}

int Px(const wxWindow* window, int dip) {
  return window->FromDIP(static_cast<int>(std::lround(dip * scale)));
}

int Dip(const wxWindow* window, int pixels) {
  return static_cast<int>(std::lround(window->ToDIP(pixels) / scale));
}

}  // namespace mandua::gui
