#include <wx/app.h>
#include <wx/image.h>
#include <wx/msgdlg.h>

#include <csignal>
#include <exception>
#include <filesystem>

#include "gui/main_frame.h"

namespace {

class Application : public wxApp {
 public:
  bool OnInit() override {
    if (argc != 2) {
      wxMessageOutput::Get()->Printf("Usage: mandua-gui <notes-directory>\n");
      return false;
    }
    wxInitAllImageHandlers();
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
