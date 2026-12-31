#include <wx/app.h>
#include <wx/font.h>
#include <wx/image.h>
#include <wx/msgdlg.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#ifdef __WXGTK__
#include <fontconfig/fontconfig.h>
#include <gtk/gtk.h>
#endif

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/places.h"
#include "mandua/settings.h"

#include "desktop/diagram_view.h"
#include "desktop/login.h"
#include "desktop/main_frame.h"
#include "desktop/menus.h"
#include "desktop/notes_place.h"
#include "desktop/theme.h"
#include "desktop/tray.h"

namespace {

#ifdef __WXMSW__
// Fonts beside the program, as few computers have them.
void UseOwnFonts() {
  const std::filesystem::path program(
      wxStandardPaths::Get().GetExecutablePath().wc_str());
  for (const auto& font : mandua::pdf::FontsOf(program.parent_path())) {
    wxFont::AddPrivateFont(font.c_str());
  }
}
#endif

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
      // Tells them apart in the style sheet.
      gtk_style_context_add_class(gtk_widget_get_style_context(widget),
                                  "question");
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

#ifdef __WXGTK__
// The pointer is a hand over every button, checkbox and choice, also in the
// dialogs that wxWidgets makes.
void PointAtButtons() {
  const auto point = [](GSignalInvocationHint*, guint, const GValue* values,
                        gpointer) -> gboolean {
    auto* widget = GTK_WIDGET(g_value_get_object(values));
    if (!GTK_IS_BUTTON(widget)) return TRUE;
    if (auto* window = gtk_button_get_event_window(GTK_BUTTON(widget))) {
      auto* hand =
          gdk_cursor_new_from_name(gtk_widget_get_display(widget), "pointer");
      gdk_window_set_cursor(window, hand);
      if (hand != nullptr) g_object_unref(hand);
    }
    return TRUE;
  };
  // Only then do they have a window.
  g_signal_add_emission_hook(g_signal_lookup("realize", GTK_TYPE_WIDGET), 0,
                             point, nullptr, nullptr);
}
#endif

#ifdef __WXGTK__
// Lets the keyboard go through the buttons of a question only: GTK makes its
// texts selectable, and so they take the focus. The mouse still selects them.
void SkipTextsOfQuestions() {
  const auto skip = [](GSignalInvocationHint*, guint, const GValue* values,
                       gpointer) -> gboolean {
    auto* widget = GTK_WIDGET(g_value_get_object(values));
    if (GTK_IS_LABEL(widget) &&
        gtk_widget_get_ancestor(widget, GTK_TYPE_MESSAGE_DIALOG) != nullptr) {
      gtk_widget_set_can_focus(widget, FALSE);
    }
    return TRUE;
  };
  // Before the dialog chooses what has the focus first.
  g_signal_add_emission_hook(g_signal_lookup("realize", GTK_TYPE_WIDGET), 0,
                             skip, nullptr, nullptr);
}
#endif

// There is no window to show: the app was running already, or was closed before
// its notes were found.
bool handed_over = false;

class Application : public wxApp {
 public:
  bool OnInit() override {
    // As the program that reminds starts it.
    wxString reminder;
    // As the session starts it.
    const bool hidden = argc == 2 && wxString(argv[1]) == "--hidden";
    const bool reminded =
        argc == 2 && wxString(argv[1]).StartsWith("--reminder=", &reminder);
    if (argc > 2) {
      wxMessageOutput::Get()->Printf("mandua-gui [<folder>]\n");
      return false;
    }
    wxInitAllImageHandlers();
    mandua::gui::ImproveMenus();
#ifdef __WXMSW__
    UseOwnFonts();
#endif
#ifdef __WXGTK__
    DetachDialogs();
    PointAtButtons();
    SkipTextsOfQuestions();
#endif
    try {
      const auto root = argc == 2 && !reminded && !hidden
                            ? mandua::PathFromUtf8(argv[1].utf8_string())
                            : mandua::NotesFolder();
      // It may be running with its window closed.
      handed_over =
          !(hidden ? WaitForNotes() : Only(root, reminder.utf8_string()));
      if (handed_over) return false;
      const auto found =
          mandua::gui::FindFolder(hidden ? mandua::NotesFolder() : root);
      // Another one may have been chosen.
      if (!found || (*found != root && !Only(*found, ""))) {
        handed_over = true;
        return false;
      }
      auto* frame = Show(*found, hidden);
      // The fonts of the system are read apart, before a diagram needs them.
      mandua::gui::WarmDiagrams();
      frame->CallAfter([frame, reminder, reminded] {
        // First, as it would not find what the other forgets.
        if (reminded) frame->OpenReminder(reminder.utf8_string());
        frame->StartReminding();
      });
    } catch (const std::exception& error) {
      wxMessageBox(wxString::FromUTF8(error.what()), "Mandu'a");
      return false;
    }
#ifdef __WXMSW__
    // When the session ends the app does too: staying would hold up Windows.
    Bind(wxEVT_QUERY_END_SESSION, [](wxCloseEvent& event) {
      auto* frame =
          dynamic_cast<mandua::gui::MainFrame*>(wxTheApp->GetTopWindow());
      if (frame == nullptr || !event.CanVeto()) return event.Skip();
      frame->QuitCommand();
      // Something could not be saved, and the user chose to stay.
      if (!frame->IsBeingDeleted()) event.Veto();
    });
#endif
#ifdef __UNIX__
    // Closing the window saves, so termination requests go through it.
    for (const int signal : {SIGINT, SIGTERM}) {
      SetSignalHandler(signal, [](int) {
        auto* window = wxTheApp->GetTopWindow();
        if (auto* frame = dynamic_cast<mandua::gui::MainFrame*>(window)) {
          frame->QuitCommand();
        } else if (window != nullptr) {
          window->Close();
        }
      });
    }
#endif
    return true;
  }

#ifndef __WXGTK__
  // Dialogs get our colours before they are seen.
  int FilterEvent(wxEvent& event) override {
    if (event.GetEventType() == wxEVT_INIT_DIALOG) {
      mandua::gui::Dress(static_cast<wxWindow*>(event.GetEventObject()));
    }
#ifdef __WXMSW__
    if (event.GetEventType() == wxEVT_MENU_OPEN) {
      const auto* menu = static_cast<wxMenuEvent&>(event).GetMenu();
      if (menu != nullptr) mandua::gui::DressMenu(menu);
    }
#endif
    return Event_Skip;
  }
#endif

 private:
  // Claims the notes, or shows the app that has them, once it is there.
  bool Only(const std::filesystem::path& root, const std::string& reminder) {
    using std::chrono::steady_clock;
    const auto end = steady_clock::now() + std::chrono::seconds(10);
    while (true) {
      if (auto claim = mandua::gui::Claim::Take(root)) {
        claim_ = std::move(claim);
        return true;
      }
      if (mandua::gui::ShowOpenApp(root, reminder)) return false;
      if (steady_clock::now() > end) {
        throw std::runtime_error(
            mandua::Tr("Mandu'a is already open with these notes, but it does "
                       "not answer. Wait a moment and try again."));
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }

  // Claims the notes once they are there, unless another app does.
  bool WaitForNotes() {
    while (true) {
      const auto root = mandua::NotesFolder();
      auto claim = mandua::gui::Claim::Take(root);
      if (!claim) return false;
      if (!mandua::IsMissing(root)) {
        claim_ = std::move(claim);
        return true;
      }
      // Whoever opens the app meanwhile is asked about them.
      claim.reset();
      std::this_thread::sleep_for(std::chrono::seconds(3));
      // Asks the desktop something, which ends this if the session did.
      wxGetMousePosition();
      if (!mandua::gui::StartsAtLogin()) return false;
    }
  }

  mandua::gui::MainFrame* Show(const std::filesystem::path& root,
                               bool hidden = false) {
    mandua::AdoptSettings(root);
    mandua::Speak(mandua::LoadSettings(root).language);
    mandua::KeepNotesFolder(root);
    auto* frame = new mandua::gui::MainFrame(
        root, [this](const std::filesystem::path& other) {
          // The app ends when it has no window, so the new one comes first.
          auto* before = frame_;
          std::error_code ignored;
          if (!std::filesystem::equivalent(other, root_, ignored)) {
            auto claim = mandua::gui::Claim::Take(other);
            if (!claim) {
              // Another app has those.
              static_cast<void>(mandua::gui::ShowOpenApp(other, ""));
              before->Close(/*force=*/true);
              return;
            }
            claim_ = std::move(claim);
          }
          auto* next = Show(other);
          before->Close(/*force=*/true);
          next->CallAfter([next] {
            next->StartReminding();
          });
        });
    frame_ = frame;
    SetTopWindow(frame);
    root_ = root;
    hidden ? frame->StayHidden() : static_cast<void>(frame->Show());
    return frame;
  }

  wxFrame* frame_ = nullptr;
  std::filesystem::path root_;
  std::unique_ptr<mandua::gui::Claim> claim_;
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
  const int code = wxEntry(argc, argv);
  // For wxWidgets, not beginning is an error.
  return handed_over ? 0 : code;
}
