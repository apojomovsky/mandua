#include "desktop/names.h"

#include <wx/button.h>

#include <string>
#include <utility>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#elif defined(__WXMSW__)
#include <wx/access.h>
#endif

namespace mandua::gui {

#ifdef __WXGTK__
namespace {

void Tell(GtkWidget* widget, const std::string& name) {
  atk_object_set_name(gtk_widget_get_accessible(widget), name.c_str());
}

void TellButtons(GtkWidget* widget, gpointer name) {
  if (GTK_IS_BUTTON(widget)) {
    Tell(widget, *static_cast<const std::string*>(name));
  } else if (GTK_IS_CONTAINER(widget)) {
    gtk_container_forall(GTK_CONTAINER(widget), TellButtons, name);
  }
}

// The keyboard goes to a button in it, which knows nothing of the rest.
void TellChoice(GtkComboBox* choice, gpointer /*data*/) {
  const auto* name =
      static_cast<const char*>(g_object_get_data(G_OBJECT(choice), "name"));
  std::string all = name;
  if (GTK_IS_COMBO_BOX_TEXT(choice)) {
    char* value =
        gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(choice));
    if (value != nullptr) all += std::string(", ") + value;
    g_free(value);
  }
  TellButtons(GTK_WIDGET(choice), &all);
}

}  // namespace

void NameIt(wxWindow* control, const wxString& name) {
  auto* widget = static_cast<GtkWidget*>(control->GetHandle());
  // What scrolls is inside of something else.
  if (GTK_IS_SCROLLED_WINDOW(widget)) {
    GtkWidget* inside = gtk_bin_get_child(GTK_BIN(widget));
    if (inside != nullptr) widget = inside;
  }
  const std::string text = name.utf8_string();
  if (GTK_IS_COMBO_BOX(widget)) {
    g_object_set_data_full(G_OBJECT(widget), "name", g_strdup(text.c_str()),
                           g_free);
    g_signal_connect(widget, "changed", G_CALLBACK(TellChoice), nullptr);
    return TellChoice(GTK_COMBO_BOX(widget), nullptr);
  }
  Tell(widget, text);
}
#elif defined(__WXMSW__)
namespace {

// Windows answers the rest.
class Named : public wxAccessible {
 public:
  Named(wxWindow* window, wxString name)
      : wxAccessible(window), name_(std::move(name)) {}

  wxAccStatus GetName(int child, wxString* name) override {
    if (child != wxACC_SELF) return wxACC_NOT_IMPLEMENTED;
    *name = name_;
    return wxACC_OK;
  }

 private:
  wxString name_;
};

}  // namespace

void NameIt(wxWindow* control, const wxString& name) {
  // The window deletes it.
  control->SetAccessible(new Named(control, name));
}
#else
void NameIt(wxWindow* /*control*/, const wxString& /*name*/) {}
#endif

void NameIt(wxWindow* control, wxStaticText* label) {
  wxString name = label->GetLabel();
  // What it does matters as well.
  if (wxDynamicCast(control, wxButton) != nullptr) {
    name += ", " + control->GetLabel();
  }
  NameIt(control, name);
  // A label is of what comes next, for GTK and Windows.
  label->MoveBeforeInTabOrder(control);
}

}  // namespace mandua::gui
