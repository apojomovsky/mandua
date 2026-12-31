#include "desktop/names.h"

#include <wx/button.h>

#include <memory>
#include <optional>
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

// What scrolls is inside of something else.
GtkWidget* Inside(wxWindow* control) {
  auto* widget = static_cast<GtkWidget*>(control->GetHandle());
  if (!GTK_IS_SCROLLED_WINDOW(widget)) return widget;
  GtkWidget* inside = gtk_bin_get_child(GTK_BIN(widget));
  return inside != nullptr ? inside : widget;
}

// What is known of a list, which goes with it.
struct Told {
  SpokenRows rows;
  GtkWidget* widget = nullptr;
  // The last one that was told.
  int at = -1;
  bool focused = false;
  wxString text;
};

constexpr char kRows[] = "mandua-rows";

Told* RowsOf(gpointer list) {
  return static_cast<Told*>(g_object_get_data(G_OBJECT(list), kRows));
}

// A row has no widget. It says what it is by itself, to the readers that ask.
struct Row {
  AtkObject parent;
  int at;
};

int IndexOf(AtkObject* row) {
  return reinterpret_cast<Row*>(row)->at;
}

AtkStateSet* StatesOf(AtkObject* row) {
  AtkStateSet* states = atk_state_set_new();
  AtkObject* list = atk_object_get_parent(row);
  const Told* told = list == nullptr ? nullptr : RowsOf(list);
  if (told == nullptr) {
    atk_state_set_add_state(states, ATK_STATE_DEFUNCT);
    return states;
  }
  for (const AtkStateType state :
       {ATK_STATE_ENABLED, ATK_STATE_SENSITIVE, ATK_STATE_VISIBLE,
        ATK_STATE_SHOWING, ATK_STATE_FOCUSABLE, ATK_STATE_SELECTABLE}) {
    atk_state_set_add_state(states, state);
  }
  if (told->rows.selected() == IndexOf(row)) {
    atk_state_set_add_state(states, ATK_STATE_SELECTED);
    if (gtk_widget_has_focus(told->widget)) {
      atk_state_set_add_state(states, ATK_STATE_FOCUSED);
    }
  }
  return states;
}

GType RowType() {
  static const GType type = g_type_register_static_simple(
      ATK_TYPE_OBJECT, "mandua-row", sizeof(AtkObjectClass),
      +[](gpointer its, gpointer) {
        ATK_OBJECT_CLASS(its)->get_index_in_parent = IndexOf;
        ATK_OBJECT_CLASS(its)->ref_state_set = StatesOf;
      },
      sizeof(Row), nullptr, GTypeFlags{});
  return type;
}

AtkObject* MakeRow(AtkObject* list, const Told& told, int at) {
  auto* row = ATK_OBJECT(g_object_new(RowType(), nullptr));
  reinterpret_cast<Row*>(row)->at = at;
  atk_object_set_role(row, ATK_ROLE_LIST_ITEM);
  atk_object_set_name(row, told.rows.text(at).utf8_str());
  atk_object_set_parent(row, list);
  return row;
}

// The object of a list is made by GTK, which knows only of widgets. Those of
// that kind ask here first.
AtkObjectClass& Before() {
  static AtkObjectClass before;
  return before;
}

int CountRows(AtkObject* list) {
  const Told* told = RowsOf(list);
  return told != nullptr ? told->rows.count() : Before().get_n_children(list);
}

AtkObject* FindRow(AtkObject* list, int at) {
  const Told* told = RowsOf(list);
  if (told == nullptr) return Before().ref_child(list, at);
  if (at < 0 || at >= told->rows.count()) return nullptr;
  return MakeRow(list, *told, at);
}

AtkStateSet* ListStates(AtkObject* list) {
  AtkStateSet* states = Before().ref_state_set(list);
  if (RowsOf(list) != nullptr) {
    atk_state_set_add_state(states, ATK_STATE_MANAGES_DESCENDANTS);
  }
  return states;
}

// False if GTK gave it another kind of object.
bool AskHereFirst(AtkObject* list) {
  static AtkObjectClass* asks = nullptr;
  AtkObjectClass* its = ATK_OBJECT_GET_CLASS(list);
  if (asks == nullptr) {
    asks = its;
    Before() = *its;
    its->get_n_children = CountRows;
    its->ref_child = FindRow;
    its->ref_state_set = ListStates;
  }
  return asks == its;
}

}  // namespace

void NameRows(wxWindow* list, SpokenRows rows) {
  GtkWidget* widget = Inside(list);
  AtkObject* object = gtk_widget_get_accessible(widget);
  if (!AskHereFirst(object)) return;
  atk_object_set_role(object, ATK_ROLE_LIST);
  auto told = std::make_unique<Told>();
  told->rows = std::move(rows);
  told->widget = widget;
  g_object_set_data_full(
      G_OBJECT(object), kRows, told.release(), +[](gpointer its) {
        const std::unique_ptr<Told> gone(static_cast<Told*>(its));
      });
  // A reader may keep the object for longer than the window lives.
  g_signal_connect(widget, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer its) {
                     g_object_set_data(G_OBJECT(its), kRows, nullptr);
                   }),
                   object);
}

void TellRow(wxWindow* list) {
  AtkObject* object = gtk_widget_get_accessible(Inside(list));
  Told* told = RowsOf(object);
  if (told == nullptr) return;
  const bool focused = gtk_widget_has_focus(told->widget);
  const int at = told->rows.selected();
  const wxString text = at < 0 ? wxString() : told->rows.text(at);
  const bool same =
      at == told->at && text == told->text && focused == told->focused;
  told->at = at;
  told->text = text;
  told->focused = focused;
  if (same || at < 0) return;
  if (focused) {
    AtkObject* row = MakeRow(object, *told, at);
    g_signal_emit_by_name(object, "active-descendant-changed", row);
    g_object_unref(row);
  } else if (told->rows.aloud &&
             g_signal_lookup("notification", ATK_TYPE_OBJECT) != 0) {
    // 1 is polite: after what is being said. Older systems have no such signal.
    g_signal_emit_by_name(object, "notification",
                          static_cast<const char*>(text.utf8_str()), 1);
  }
}

void NameIt(wxWindow* control, const wxString& name) {
  GtkWidget* widget = Inside(control);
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
  // The one of a window, which deletes it.
  static Named* Of(wxWindow* window) {
    auto* named = dynamic_cast<Named*>(window->GetAccessible());
    if (named == nullptr) {
      named = new Named(window);
      window->SetAccessible(named);
    }
    return named;
  }

  explicit Named(wxWindow* window) : wxAccessible(window) {}

  void SetName(const wxString& name) { name_ = name; }

  wxAccStatus GetName(int child, wxString* name) override {
    if (child == wxACC_SELF) {
      *name = name_;
      return wxACC_OK;
    }
    if (!Has(child)) return wxACC_NOT_IMPLEMENTED;
    *name = rows_->text(child - 1);
    return wxACC_OK;
  }

  // The rows count from 1.
  wxAccStatus GetChildCount(int* count) override {
    if (!rows_) return wxACC_NOT_IMPLEMENTED;
    *count = rows_->count();
    return wxACC_OK;
  }

  wxAccStatus GetChild(int child, wxAccessible** object) override {
    if (!Has(child)) return wxACC_NOT_IMPLEMENTED;
    *object = nullptr;
    return wxACC_OK;
  }

  wxAccStatus GetRole(int child, wxAccRole* role) override {
    if (!rows_) return wxACC_NOT_IMPLEMENTED;
    *role = child == wxACC_SELF ? wxROLE_SYSTEM_LIST : wxROLE_SYSTEM_LISTITEM;
    return wxACC_OK;
  }

  wxAccStatus GetState(int child, long* state) override {  // NOLINT
    if (!Has(child)) return wxACC_NOT_IMPLEMENTED;
    *state = wxACC_STATE_SYSTEM_FOCUSABLE | wxACC_STATE_SYSTEM_SELECTABLE;
    if (rows_->selected() == child - 1) {
      *state |= wxACC_STATE_SYSTEM_SELECTED;
      if (GetWindow()->HasFocus()) *state |= wxACC_STATE_SYSTEM_FOCUSED;
    }
    return wxACC_OK;
  }

  wxAccStatus GetFocus(int* child, wxAccessible** object) override {
    if (!rows_ || !GetWindow()->HasFocus()) return wxACC_NOT_IMPLEMENTED;
    *child = rows_->selected() + 1;
    *object = nullptr;
    return wxACC_OK;
  }

  void SetRows(SpokenRows rows) { rows_ = std::move(rows); }

  void Tell() {
    if (!rows_) return;
    const bool focused = GetWindow()->HasFocus();
    const int at = rows_->selected();
    const wxString text = at < 0 ? wxString() : rows_->text(at);
    const bool same = at == at_ && text == text_ && focused == focused_;
    at_ = at;
    text_ = text;
    focused_ = focused;
    if (same || at < 0 || !(focused || rows_->aloud)) return;
    NotifyEvent(wxACC_EVENT_OBJECT_FOCUS, GetWindow(), wxOBJID_CLIENT, at + 1);
  }

 private:
  [[nodiscard]] bool Has(int child) const {
    return rows_ && child > 0 && child <= rows_->count();
  }

  wxString name_;
  std::optional<SpokenRows> rows_;
  // The last one that was told.
  int at_ = -1;
  bool focused_ = false;
  wxString text_;
};

}  // namespace

void NameIt(wxWindow* control, const wxString& name) {
  Named::Of(control)->SetName(name);
}

void NameRows(wxWindow* list, SpokenRows rows) {
  Named::Of(list)->SetRows(std::move(rows));
}

void TellRow(wxWindow* list) {
  Named::Of(list)->Tell();
}
#else
void NameIt(wxWindow* /*control*/, const wxString& /*name*/) {}
void NameRows(wxWindow* /*list*/, SpokenRows /*rows*/) {}
void TellRow(wxWindow* /*list*/) {}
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
