#include <wx/filedlg.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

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

std::optional<std::pair<fs::path, pdf::Profile>> MainFrame::AskExport(
    const std::string& id) {
  const auto usual = pdf::UsualPath(id);
  // The last one used goes first, so that Enter is enough.
  std::vector<pdf::ProfileName> profiles(std::begin(pdf::kProfiles),
                                         std::end(pdf::kProfiles));
  const auto last = pdf::LastProfile(root_);
  std::stable_partition(profiles.begin(), profiles.end(),
                        [last](const pdf::ProfileName& name) {
                          return name.profile == last;
                        });
  auto typed = Utf(ShortPath(usual));
  const auto rows = [&](const wxString& query) {
    typed = query.Strip(wxString::both);
    std::vector<ListItem> items;
    if (!typed.empty()) {
      const auto path = pdf::PathOf(typed.utf8_string(), id);
      const auto detail = Exists(path) ? Tr("replaces the file") : wxString();
      for (const auto& name : profiles) {
        ListItem item{ListItem::Kind::kCreate,
                      Utf(std::string(name.key)),
                      Tr(name.title),
                      detail,
                      0,
                      true};
        item.line = Tr(name.about);
        items.push_back(std::move(item));
      }
    }
    items.push_back({ListItem::Kind::kCreate, "", Tr("Choose Another Place..."),
                     "", 0, true});
    return items;
  };
  std::optional<ListItem> choice;
  while (true) {
    Palette palette(this, Tr("Where to export"), rows, typed);
    palette.Shrink(static_cast<int>(profiles.size()) + 1);
    choice = palette.Choose();
    if (!choice) return std::nullopt;
    if (!choice->key.empty()) break;
    // What it is for is still to be chosen.
    wxFileDialog dialog(this, Tr("Export to PDF"),
                        Utf(usual.parent_path().string()),
                        Utf(usual.filename().string()), "PDF|*.pdf", wxFD_SAVE);
    if (dialog.ShowModal() != wxID_OK) return std::nullopt;
    typed = Utf(ShortPath(pdf::PathOf(dialog.GetPath().utf8_string(), id)));
  }
  auto path = pdf::PathOf(typed.utf8_string(), id);
  if (Exists(path)) {
    wxMessageDialog question(this, Tr("Replace {0}?", ShortPath(path)),
                             Tr("Export to PDF"), wxYES_NO | wxNO_DEFAULT);
    question.SetExtendedMessage(Tr("The file that is there will be lost."));
    if (!Confirmed(question, Tr("&Replace"), Tr("&Cancel")))
      return std::nullopt;
  }
  return std::pair(std::move(path), pdf::ProfileOf(choice->key.utf8_string()));
}

void MainFrame::ExportPdfCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  const auto id = document->Id();
  const auto asked = AskExport(id);
  document->Focus();
  if (!asked) return;
  const auto& [path, profile] = *asked;
  Guard([&] {
    pdf::Document made;
    {
      const wxBusyCursor busy;
      // As it is on the screen, saved or not.
      made = SharedExporter().Export({root_, id, document->Text().Bytes()},
                                     pdf::FormatOf(profile, root_));
      pdf::Save(path, made);
    }
    RememberExportFolder(path.parent_path());
    RememberExportProfile(pdf::NameOf(profile).key);
    Report(Tr("Exported to {0}", ShortPath(path)));
    wxMessageDialog done(
        this, Tr("Exported to {0}", ShortPath(path)), Tr("Export to PDF"),
        wxOK | wxCANCEL |
            (made.problems.empty() ? wxICON_NONE : wxICON_WARNING));
    wxString details =
        Trn(static_cast<std::size_t>(made.pages), "{0} page", "{0} pages");
    for (const auto& problem : made.problems) details += "\n" + Utf(problem);
    done.SetExtendedMessage(details);
    done.SetOKCancelLabels(Tr("Open"), Tr("Close"));
    if (done.ShowModal() == wxID_OK &&
        !wxLaunchDefaultApplication(Utf(path.string()))) {
      Report(Tr("No app could open {0}", ShortPath(path)), /*warning=*/true);
    }
  });
}

}  // namespace mandua::gui
