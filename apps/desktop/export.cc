#include <wx/filedlg.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"

#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/palette.h"
#include "desktop/question.h"

namespace mandua::gui {
namespace {

namespace fs = std::filesystem;

pdf::Exporter& SharedExporter() {
  static pdf::Exporter exporter(pdf::FontsOf(
      PathFromUtf8(wxStandardPaths::Get().GetExecutablePath().utf8_string())
          .parent_path()));
  return exporter;
}

bool Exists(const fs::path& path) {
  std::error_code ignored;
  return fs::exists(path, ignored);
}

}  // namespace

std::optional<fs::path> MainFrame::AskExportPath(const std::string& id) {
  const auto usual = pdf::UsualPath(id);
  Palette palette(
      this, Tr("Where to export"),
      [&id](const wxString& query) {
        std::vector<ListItem> items;
        const auto typed = query.Strip(wxString::both).utf8_string();
        if (!typed.empty()) {
          const auto path = pdf::PathOf(typed, id);
          const auto shown = ShortPath(path);
          items.push_back({ListItem::Kind::kCreate, Utf(typed),
                           Exists(path) ? Tr("Replace {0}", shown)
                                        : Tr("Export to {0}", shown),
                           "", 0, true});
        }
        items.push_back({ListItem::Kind::kCreate, "",
                         Tr("Choose Another Place..."), "", 0, true});
        return items;
      },
      Utf(ShortPath(usual)));
  palette.Shrink(2);
  const auto choice = palette.Choose();
  if (!choice) return std::nullopt;
  if (choice->key.empty()) {
    wxFileDialog dialog(this, Tr("Export to PDF"),
                        Utf(usual.parent_path().string()),
                        Utf(usual.filename().string()), "PDF|*.pdf",
                        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK) return std::nullopt;
    return pdf::PathOf(dialog.GetPath().utf8_string(), id);
  }
  auto path = pdf::PathOf(choice->key.utf8_string(), id);
  if (Exists(path)) {
    wxMessageDialog question(this, Tr("Replace {0}?", ShortPath(path)),
                             Tr("Export to PDF"), wxYES_NO | wxNO_DEFAULT);
    question.SetExtendedMessage(Tr("The file that is there will be lost."));
    if (!Confirmed(question, Tr("&Replace"), Tr("&Cancel")))
      return std::nullopt;
  }
  return path;
}

void MainFrame::ExportPdfCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  const auto id = document->Id();
  const auto path = AskExportPath(id);
  document->Focus();
  if (!path) return;
  Guard([&] {
    pdf::Document made;
    {
      const wxBusyCursor busy;
      // As it is on the screen, saved or not.
      made = SharedExporter().Export({root_, id, document->Text().Bytes()},
                                     pdf::LoadFormat(root_));
      pdf::Save(*path, made);
    }
    RememberExportFolder(path->parent_path());
    Report(Tr("Exported to {0}", ShortPath(*path)));
    wxMessageDialog done(
        this, Tr("Exported to {0}", ShortPath(*path)), Tr("Export to PDF"),
        wxOK | wxCANCEL |
            (made.problems.empty() ? wxICON_NONE : wxICON_WARNING));
    wxString details =
        Trn(static_cast<std::size_t>(made.pages), "{0} page", "{0} pages");
    for (const auto& problem : made.problems) details += "\n" + Utf(problem);
    done.SetExtendedMessage(details);
    done.SetOKCancelLabels(Tr("Open"), Tr("Close"));
    if (done.ShowModal() == wxID_OK &&
        !wxLaunchDefaultApplication(Utf(path->string()))) {
      Report(Tr("No app could open {0}", ShortPath(*path)), /*warning=*/true);
    }
  });
}

}  // namespace mandua::gui
