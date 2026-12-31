#include "desktop/notes_place.h"

#include <wx/dirdlg.h>
#include <wx/msgdlg.h>
#include <wx/utils.h>

#include <exception>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/places.h"
#include "mandua/settings.h"

#include "desktop/language.h"
#include "desktop/question.h"
#include "desktop/system_look.h"
#include "desktop/theme.h"

namespace mandua::gui {

std::optional<std::filesystem::path> AskForFolder(wxWindow* parent) {
  wxDirDialog chooser(parent, Tr("Choose the folder of your notes"),
                      wxGetHomeDir(), wxDD_DIR_MUST_EXIST);
  if (chooser.ShowModal() != wxID_OK) return std::nullopt;
  auto folder = PathFromUtf8(chooser.GetPath().utf8_string());
  // GTK completes a path that is typed with the only folder that it has.
  if (folder.filename() == ".mandua") folder = folder.parent_path();
  const auto notes = LookAtFolder(folder);
  const Question::Words words{
      Tr("Use {0}?", Utf(ShortPath(folder))),
      Trn(notes,
          "It has {0} note. Nothing is moved or converted. Mandu'a "
          "keeps its settings there, in a hidden folder.",
          "It has {0} notes. Nothing is moved or converted. Mandu'a keeps "
          "its settings there, in a hidden folder."),
      Tr("Use This Folder"), Tr("Cancel")};
  if (!Question(parent, Tr("Use this folder"), words, /*harmless=*/true)
           .Ask()) {
    return std::nullopt;
  }
  RememberNotesFolder(folder);
  return folder;
}

std::optional<std::filesystem::path> FindFolder(std::filesystem::path root) {
  while (IsMissing(root)) {
    // Its settings are missing too.
    auto settings = LoadSettings(root);
    Speak(settings.language);
    ResolveTheme(settings, SystemIsLight());
    ApplyTheme(settings);
    const Question::Words words{Tr("Your notes folder is not here"),
                                Utf(TellMissing(root)), Tr("Look Again"),
                                Tr("Choose Another Folder...")};
    const auto again =
        Question(nullptr, "Mandu'a", words, /*harmless=*/true).Choose();
    if (!again) return std::nullopt;
    if (*again) continue;
    try {
      if (const auto other = AskForFolder(nullptr)) root = *other;
    } catch (const std::exception& error) {
      wxMessageBox(wxString::FromUTF8(error.what()), "Mandu'a");
    }
  }
  return root;
}

}  // namespace mandua::gui
