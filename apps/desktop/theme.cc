#include "desktop/theme.h"

#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#include "desktop/menus.h"
#endif

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dc.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif
#ifdef __WXMSW__
#include <windows.h>
// After the one that it needs.
#include <uxtheme.h>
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
// Names between at signs are colours, and lengths that follow the zoom.
constexpr const char* kStyle =
    R"(window.background, dialog.background, tooltip.background {
  background-color: @popup@; color: @text@; font-family: Inter;
}
window.background { background-color: @sidebar@; }
window.question.background, dialog.background,
messagedialog.background { background-color: @popup@; }
messagedialog box, messagedialog .dialog-action-area, dialog .dialog-vbox,
filechooser box, filechooser stack, filechooser actionbar,
filechooser actionbar box, filechooser placessidebar,
filechooser placessidebar list, filechooser scrolledwindow {
  background-image: none; background-color: transparent; border-color: @border@;
}
tooltip, messagedialog, filechooser { font-size: @10pt@; font-family: Inter; }
tooltip.background {
  background-image: none; border: 1px solid @outline@; border-radius: 6px;
}
tooltip * { background-color: transparent; color: @text@; }
check, radio {
  min-width: @14px@; min-height: @14px@;
  background-image: none; background-color: transparent;
  border: 1px solid @muted@; box-shadow: none;
}
check { border-radius: @4px@; }
check:checked, radio:checked, check:indeterminate {
  background-color: @accent@; border-color: @accent@; color: @surface@;
}
entry, spinbutton {
  background-image: none; background-color: @surface@; color: @text@;
  border: 1px solid @outline@; border-radius: 8px; box-shadow: none;
  min-height: @30px@; caret-color: @accent@;
}
entry { padding: 0 10px; }
textview, textview text { background-color: @surface@; color: @text@; }
textview { padding: @6px@ @10px@; }
selection, entry selection { background-color: @selection@; color: @bright@; }
treeview.view, treeview.view header button {
  background-color: @surface@; color: @text@; border-color: @border@;
}
treeview.view:selected, row:selected {
  background-color: @row@; color: @bright@;
}
button {
  background-image: none; background-color: @raised@; color: @text@;
  border: 1px solid @outline@; border-radius: 8px;
  min-height: @30px@; padding-top: 1px; padding-bottom: 1px;
  box-shadow: none; text-shadow: none; -gtk-icon-shadow: none;
}
button:hover { background-color: @row@; color: @bright@; }
button:focus { border-color: @accent@; outline: none; }
button:disabled { color: @muted@; }
button.default, button.suggested-action {
  background-color: @accent@; border-color: @accent@; color: @surface@;
}
messagedialog .dialog-action-area { padding: 0 12px 12px 12px; }
messagedialog .dialog-action-area button { margin: 0 4px; }
messagedialog button.default {
  background-color: @raised@; border-color: @outline@; color: @text@;
}
messagedialog button.default:focus { border-color: @accent@; }
spinbutton button, combobox entry button {
  background-color: transparent; border-color: transparent;
}
spinbutton button { min-width: @22px@; }
entry:focus, spinbutton:focus-within { border-color: @accent@; }
menubar, menu { color: @text@; font-family: Inter; font-size: @10pt@; }
menubar {
  background-color: @sidebar@; border: none; box-shadow: none;
  min-height: @42px@;
}
menubar > menuitem { padding: 0 8px; margin: 5px 0; border-radius: 6px; }
headerbar {
  background-image: none; background-color: @sidebar@; border: none;
  box-shadow: none; padding: 0; min-height: 0;
}
.mandua-row { background-color: @sidebar@; }
.mandua-row > image { margin: 0 8px 0 12px; }
.mandua-places {
  background-color: @surface@; border: 1px solid @border@; border-radius: 8px;
  padding: 1px;
}
.mandua-places > button {
  min-width: 0; min-height: @24px@; padding: 0 10px; box-shadow: none;
  margin: 0;
  background-color: transparent; border: none; border-radius: 6px;
}
.mandua-places > button label {
  color: @muted@; font-family: Inter; font-size: @10pt@; margin-left: 7px;
}
.mandua-places > button:hover label { color: @text@; }
.mandua-places > button.on { background-color: @row@; }
.mandua-places > button.on label { color: @bright@; }
.mandua-places > button label.count,
.mandua-places > button.on label.count { color: @accent@; }
.mandua-row > label {
  color: @muted@; font-family: Inter; font-size: @10pt@; margin: 0 12px;
}
.mandua-row > button {
  min-width: @28px@; min-height: @28px@; padding: 0; margin-left: 2px;
  background-color: transparent; border: none; border-radius: 6px;
}
.mandua-row > button:last-child { margin-right: 8px; }
.mandua-row > button:hover, .mandua-row > button.on { background-color: @raised@; }
menubar > menuitem:hover {
  background-color: @raised@; color: @bright@; box-shadow: none;
}
menu {
  background-color: @popup@; border: 1px solid @outline@; padding: 4px;
}
menu menuitem { padding: 4px 10px; border-radius: 6px; }
menu menuitem:hover { background-color: @row@; color: @bright@; }
menu menuitem check, menu menuitem check:checked, menu menuitem check:hover {
  background-color: transparent; border-color: transparent; color: @accent@;
}
menu separator { background-color: @outline@; min-height: 1px; margin: 4px 6px; }
menu accelerator { color: @muted@; }
scrollbar, scrollbar trough { background-color: transparent; border: none; }
scrollbar slider {
  background-color: @thumb@; border: 2px solid transparent;
  border-radius: 8px; min-width: 6px; min-height: 40px;
}
)";

void ApplyGtkStyle(bool light) {
  const auto css = [](const wxColour& colour) {
    return colour.GetAsString(wxC2S_HTML_SYNTAX).ToStdString();
  };
  const std::string points = std::to_string(std::lround(10 * scale));
  const auto pixels = [](double length) {
    return std::to_string(std::lround(length * scale)) + "px";
  };
  std::string style = kStyle;
  const auto put = [&style](const std::string& name, const std::string& value) {
    const std::string mark = "@" + name + "@";
    for (auto at = style.find(mark); at != std::string::npos;
         at = style.find(mark, at + value.size())) {
      style.replace(at, mark.size(), value);
    }
  };
  put("10pt", points + "pt");
  for (const int length : {4, 6, 10, 14, 22, 24, 28, 30, 42}) {
    put(std::to_string(length) + "px", pixels(length));
  }
  put("sidebar", css(theme.sidebar));
  put("surface", css(theme.surface));
  put("raised", css(theme.raised));
  put("row", css(theme.row));
  put("popup", css(theme.popup));
  put("border", css(theme.border));
  put("outline", css(theme.outline));
  put("thumb", css(theme.thumb));
  put("text", css(theme.text));
  put("bright", css(theme.bright));
  put("muted", css(theme.muted));
  put("accent", css(theme.accent));
  put("selection", css(theme.selection));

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
  theme = {Rgb(from.sidebar),    Rgb(from.surface),      Rgb(from.raised),
           Rgb(from.row),        Rgb(from.popup),        Rgb(from.border),
           Rgb(from.outline),    Rgb(from.thumb),        Rgb(from.text),
           Rgb(from.bright),     Rgb(from.muted),        Rgb(from.accent),
           Rgb(from.link),       Rgb(from.selection),    Rgb(from.date),
           Rgb(from.overdue),    Rgb(from.warning),      Rgb(from.good),
           Rgb(from.code),       Rgb(from.code_keyword), Rgb(from.code_string),
           Rgb(from.code_number)};
  scale = ZoomPercent(settings.zoom) / 100.0;
#ifdef __WXGTK__
  ApplyGtkStyle(light);
#elif defined(__WXMSW__)
  DarkenSystem(!light);
#endif
}

#ifndef __WXGTK__
void Dress(wxWindow* window) {
  // Those given here before, which are not the choice of a window.
  static std::vector<wxColour> given;
  // What wxWidgets gives to fields of several lines that only show, on Windows.
  const wxColour usual = wxTextCtrl::GetClassDefaultAttributes().colBg;
  const auto free = [&usual](bool chosen, const wxColour& colour) {
    return !chosen || colour == usual ||
           std::find(given.begin(), given.end(), colour) != given.end();
  };
  const auto dress = [&free](const auto& self, wxWindow* each) -> void {
    const bool field = wxDynamicCast(each, wxTextCtrl) != nullptr ||
                       wxDynamicCast(each, wxChoice) != nullptr ||
                       wxDynamicCast(each, wxSpinCtrl) != nullptr;
    const bool button = wxDynamicCast(each, wxButton) != nullptr;
    const bool text = wxDynamicCast(each, wxStaticText) != nullptr ||
                      wxDynamicCast(each, wxCheckBox) != nullptr;
    const bool ground = wxDynamicCast(each, wxDialog) != nullptr ||
                        wxDynamicCast(each, wxPanel) != nullptr;
#ifdef __WXMSW__
    // As Windows draws them, they are always light.
    if (wxDynamicCast(each, wxChoice) != nullptr) {
      SetWindowTheme(each->GetHWND(), L"", L"");
    }
#endif
    if ((field || button || text) &&
        free(each->UseForegroundColour(), each->GetForegroundColour())) {
      each->SetForegroundColour(theme.text);
    }
    if ((field || button || ground) &&
        free(each->UseBackgroundColour(), each->GetBackgroundColour())) {
      each->SetBackgroundColour(field    ? theme.surface
                                : button ? theme.raised
                                         : theme.popup);
    }
#ifdef __WXMSW__
    DressControl(each);
#endif
    for (auto* child : each->GetChildren()) self(self, child);
    each->Refresh();
  };
#ifdef __WXMSW__
  SizeControls(window);
#endif
  dress(dress, window);
  given = {theme.text, theme.surface, theme.raised, theme.popup};
}
#endif

wxFont UiFont(double points, wxFontWeight weight) {
  return wxFont(wxFontInfo(points * scale).FaceName("Inter").Weight(weight));
}

wxString Percentage(int zoom) {
  return wxString::Format("%d%%", ZoomPercent(zoom));
}

void UseScaleOf([[maybe_unused]] wxDC& dc,
                [[maybe_unused]] const wxWindow* window) {
#ifdef __WXMSW__
  dc.GetImpl()->SetWindow(const_cast<wxWindow*>(window));
#endif
}

int Px(const wxWindow* window, int dip) {
  return window->FromDIP(static_cast<int>(std::lround(dip * scale)));
}

int Dip(const wxWindow* window, int pixels) {
  return static_cast<int>(std::lround(window->ToDIP(pixels) / scale));
}

}  // namespace mandua::gui
