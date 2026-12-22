#include <wx/app.h>
#include <wx/msgdlg.h>

#include <csignal>
#include <exception>
#include <filesystem>

#include "gui/main_frame.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace {

#ifdef __WXGTK__
constexpr const char* kStyle = R"css(
window, dialog { background-color: #17171c; color: #d6d6de; }
entry {
  background-image: none; background-color: #25252e; color: #d6d6de;
  border: 1px solid #2c2c36; border-radius: 8px; box-shadow: none;
  padding: 0 10px; min-height: 30px; caret-color: #a78bfa;
}
entry:focus { border-color: #a78bfa; }
scrollbar, scrollbar trough { background-color: transparent; border: none; }
scrollbar slider {
  background-color: #3a3a48; border: 2px solid transparent;
  border-radius: 8px; min-width: 6px; min-height: 40px;
}
)css";

void ApplyTheme() {
  g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme",
               TRUE, nullptr);
  GtkCssProvider* provider = gtk_css_provider_new();
  gtk_css_provider_load_from_data(provider, kStyle, -1, nullptr);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(provider);
}
#endif

class Application : public wxApp {
 public:
  bool OnInit() override {
    if (argc != 2) {
      wxMessageOutput::Get()->Printf("Usage: mandua-gui <notes-directory>\n");
      return false;
    }
#ifdef __WXGTK__
    ApplyTheme();
#endif
    try {
      frame_ = new mandua::gui::MainFrame(
          std::filesystem::path(argv[1].fn_str().data()));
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

wxIMPLEMENT_APP(Application);
