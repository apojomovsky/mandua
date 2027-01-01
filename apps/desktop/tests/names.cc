// Loaded into the app by GTK, to write what a screen reader would find: each
// thing on the screen that the keyboard can reach, with its kind and name, and
// what labels say.
#include <gtk/gtk.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {

std::string NameOf(AtkObject* object) {
  const char* name = atk_object_get_name(object);
  return name == nullptr ? "" : name;
}

// The name of the label that it says to have, or its own.
std::string Called(AtkObject* object) {
  std::string name;
  AtkRelationSet* relations = atk_object_ref_relation_set(object);
  AtkRelation* label = atk_relation_set_get_relation_by_type(
      relations, ATK_RELATION_LABELLED_BY);
  if (label != nullptr) {
    GPtrArray* targets = atk_relation_get_target(label);
    for (guint i = 0; i < targets->len; ++i) {
      name += NameOf(ATK_OBJECT(g_ptr_array_index(targets, i)));
    }
  }
  g_object_unref(relations);
  return name.empty() ? NameOf(object) : name;
}

// The row where the keyboard is, in a list that has rows.
void WriteRow(AtkObject* list, std::ofstream* out) {
  if (atk_object_get_role(list) != ATK_ROLE_LIST) return;
  const int count = atk_object_get_n_accessible_children(list);
  for (int i = 0; i < count; ++i) {
    AtkObject* row = atk_object_ref_accessible_child(list, i);
    if (row == nullptr) continue;
    AtkStateSet* states = atk_object_ref_state_set(row);
    if (atk_state_set_contains_state(states, ATK_STATE_FOCUSED)) {
      *out << "row\t" << NameOf(row) << '\t'
           << atk_object_get_index_in_parent(row) + 1 << " of " << count
           << '\n';
    }
    g_object_unref(states);
    g_object_unref(row);
  }
}

// What the app told by itself, one after another.
std::string& Told() {
  static std::string told;
  return told;
}

void Listen(AtkObject* list) {
  if (g_object_get_data(G_OBJECT(list), "heard") != nullptr) return;
  g_object_set_data(G_OBJECT(list), "heard", list);
  g_signal_connect(list, "active-descendant-changed",
                   G_CALLBACK(+[](AtkObject*, AtkObject* row, gpointer) {
                     Told() += "told\t" + NameOf(row) + '\n';
                   }),
                   nullptr);
  if (g_signal_lookup("notification", ATK_TYPE_OBJECT) == 0) return;
  g_signal_connect(list, "notification",
                   G_CALLBACK(+[](AtkObject*, const char* text, int, gpointer) {
                     Told() += std::string("aloud\t") + text + '\n';
                   }),
                   nullptr);
}

void Write(GtkWidget* widget, gpointer to) {
  if (!gtk_widget_get_mapped(widget)) return;
  if (gtk_widget_get_can_focus(widget) && gtk_widget_is_sensitive(widget)) {
    AtkObject* object = gtk_widget_get_accessible(widget);
    *static_cast<std::ofstream*>(to)
        << atk_role_get_name(atk_object_get_role(object)) << '\t'
        << Called(object) << '\t' << gtk_widget_get_allocated_width(widget)
        << 'x' << gtk_widget_get_allocated_height(widget)
        << (GTK_IS_CONTAINER(widget) &&
                    gtk_container_get_children(GTK_CONTAINER(widget)) != nullptr
                ? " holds others"
                : "")
        << '\n';
    Listen(object);
    if (gtk_widget_has_focus(widget)) {
      WriteRow(object, static_cast<std::ofstream*>(to));
    }
  }
  if (GTK_IS_LABEL(widget)) {
    std::string text = gtk_label_get_text(GTK_LABEL(widget));
    std::replace(text.begin(), text.end(), '\n', ' ');
    *static_cast<std::ofstream*>(to) << "says\t" << text << " \n";
  }
  if (GTK_IS_CONTAINER(widget)) {
    gtk_container_forall(GTK_CONTAINER(widget), Write, to);
  }
}

gboolean WriteAll(gpointer /*data*/) {
  const char* told = std::getenv("MANDUA_NAMES");
  if (told == nullptr) return G_SOURCE_REMOVE;
  const std::string path = told;
  {
    std::ofstream out(path + ".new");
    GList* windows = gtk_window_list_toplevels();
    for (GList* one = windows; one != nullptr; one = one->next) {
      auto* window = GTK_WIDGET(one->data);
      if (gtk_window_is_active(GTK_WINDOW(window))) Write(window, &out);
    }
    g_list_free(windows);
    out << Told();
  }
  std::rename((path + ".new").c_str(), path.c_str());
  return G_SOURCE_CONTINUE;
}

}  // namespace

// The name that GTK looks for.
// NOLINTNEXTLINE(readability-identifier-naming)
extern "C" G_MODULE_EXPORT void gtk_module_init(gint* /*argc*/,
                                                gchar*** /*argv*/) {
  g_timeout_add(200, WriteAll, nullptr);
}
