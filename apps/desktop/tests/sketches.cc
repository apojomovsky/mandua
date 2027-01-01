// Takes pictures of all drawings of connecting devices, for a person to look
// at. Usage: xvfb-run mandua_sketches <folder>
#include <wx/app.h>
#include <wx/frame.h>
#include <wx/sizer.h>
#include <wx/utils.h>

#include <vector>

#include "desktop/sketch_panel.h"

namespace {

using mandua::gui::SketchPanel;

class Sketches : public wxApp {
 public:
  bool OnInit() override {
    if (argc != 2) return false;
    mandua::Settings settings;
    mandua::gui::ApplyTheme(settings);
    frame_ = new wxFrame(nullptr, wxID_ANY, "Sketches", wxPoint(0, 0),
                         wxSize(1280, 800), wxBORDER_NONE);
    auto* grid = new wxGridSizer(3, 10, 10);
    for (const auto sketch : mandua::kSketches) {
      panels_.push_back(new SketchPanel(frame_, sketch));
      grid->Add(panels_.back(), 0, wxALIGN_CENTRE);
    }
    frame_->SetSizer(grid);
    frame_->Show();
    CallAfter([this] {
      Take();
    });
    return true;
  }

 private:
  // The same window in each theme, as when the user changes it.
  void Take() {
    for (const bool light : {false, true}) {
      for (const int zoom : {0, 2}) {
        mandua::Settings settings;
        settings.light_theme = light;
        settings.zoom = zoom;
        mandua::gui::ApplyTheme(settings);
        for (auto* panel : panels_) panel->Restyle();
        frame_->Layout();
        wxMilliSleep(300);
        wxYield();
        const wxString name = wxString::Format("%s/%s%s.png", wxString(argv[1]),
                                               light ? "light" : "dark",
                                               zoom == 0 ? "" : "-zoomed");
        if (wxExecute("import -window root " + name, wxEXEC_SYNC) != 0) {
          result_ = 1;
        }
      }
    }
    frame_->Close();
  }

  int OnRun() override {
    wxApp::OnRun();
    return result_;
  }

  wxFrame* frame_ = nullptr;
  std::vector<SketchPanel*> panels_;
  int result_ = 0;
};

}  // namespace

wxIMPLEMENT_APP(Sketches);
