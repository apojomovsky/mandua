#include <wx/app.h>
#include <wx/image.h>
#include <wx/msgdlg.h>

#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <system_error>

#ifdef __WXGTK__
#include <fontconfig/fontconfig.h>
#include <gtk/gtk.h>
#endif

#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/settings.h"

#include "desktop/main_frame.h"

namespace {

#ifdef __WXGTK__
// Fonts installed beside the program, as few computers have them. Done without
// wxWidgets, whose way to do it crashes with some versions of Pango.
void UseOwnFonts() {
  std::error_code ignored;
  const auto folder =
      std::filesystem::read_symlink("/proc/self/exe", ignored).parent_path() /
      "fonts";
  if (!std::filesystem::is_directory(folder, ignored)) return;
  FcConfigAppFontAddDir(nullptr,
                        reinterpret_cast<const FcChar8*>(folder.c_str()));
}
#endif

#ifdef __WXGTK__
// Lets every dialog be moved on its own: some desktops, such as GNOME, fix
// those that hold up the app to its window, and move both. They still hold it
// up, as that is not up to the desktop.
void DetachDialogs() {
  const auto detach = [](GSignalInvocationHint*, guint, const GValue* values,
                         gpointer) -> gboolean {
    auto* widget = GTK_WIDGET(g_value_get_object(values));
    if (GTK_IS_WINDOW(widget) && gtk_window_get_modal(GTK_WINDOW(widget))) {
      gdk_window_set_modal_hint(gtk_widget_get_window(widget), FALSE);
    }
    return TRUE;
  };
  // The first is before the desktop knows of the window. The other is for one
  // that is shown again.
  for (const char* signal : {"realize", "map"}) {
    g_signal_add_emission_hook(g_signal_lookup(signal, GTK_TYPE_WIDGET), 0,
                               detach, nullptr, nullptr);
  }
}
#endif

class Application : public wxApp {
 public:
  bool OnInit() override {
    if (argc > 2) {
      wxMessageOutput::Get()->Printf("mandua-gui [<folder>]\n");
      return false;
    }
    wxInitAllImageHandlers();
#ifdef __WXGTK__
    DetachDialogs();
#endif
    try {
      const auto root = argc == 2
                            ? std::filesystem::path(argv[1].fn_str().data())
                            : mandua::NotesFolder();
      mandua::AdoptSettings(root);
      mandua::Speak(mandua::LoadSettings(root).language);
      frame_ = new mandua::gui::MainFrame(root);
    } catch (const std::exception& error) {
      wxMessageBox(wxString::FromUTF8(error.what()), "Mandu'a");
      return false;
    }
    frame_->Show();
    // Closing the window saves, so termination requests go through it.
    for (const int signal : {SIGINT, SIGTERM}) {
      SetSignalHandler(signal, [](int) {
        if (auto* window = wxTheApp->GetTopWindow()) window->Close();
      });
    }
    return true;
  }

 private:
  wxFrame* frame_ = nullptr;
};

}  // namespace

wxIMPLEMENT_APP_NO_MAIN(Application);

int main(int argc, char** argv) {
  mandua::SetPlaces(mandua::PlacesOfUser());
#ifdef __WXGTK__
  // Menus, drags and pop-ups are placed by position, which Wayland refuses.
  if (std::getenv("DISPLAY") != nullptr) setenv("GDK_BACKEND", "x11", 0);
  UseOwnFonts();
#endif
  return wxEntry(argc, argv);
}
