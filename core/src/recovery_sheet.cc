#include "mandua/recovery_sheet.h"

#include <stdexcept>
#include <string>
#include <system_error>

#include "mandua/dates.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"

namespace mandua {

namespace fs = std::filesystem;

pdf::Source RecoverySheet(std::string_view key) {
  std::string text = "# " + Tr("Mandu'a recovery sheet") + "\n\n";
  const auto paragraph = [&text](const std::string& words) {
    text += words + "\n\n";
  };
  paragraph(Tr("Made on {0}.", WriteDay(Now().day)));
  paragraph(
      Tr("This key opens your notes if you forget the passphrase. Nobody can "
         "make another one for you, and Mandu'a shows it only once."));
  text += "```\n" + std::string(key) + "\n```\n\n";
  paragraph("## " + Tr("How to use it"));
  text += "1. " + Tr("Install Mandu'a on a computer or a phone.") + "\n";
  text += "2. " +
          Tr("Choose Devices, I Have a Code, and give the code of your "
             "always-on device.") +
          "\n";
  text +=
      "3. " + Tr("Type this key where it asks for the passphrase.") + "\n\n";
  paragraph("## " + Tr("How to keep it"));
  text += "- " +
          Tr("On paper, with your important documents. Not beside your "
             "devices, nor among your notes.") +
          "\n";
  text += "- " +
          Tr("Whoever has it and one of your devices or connection codes can "
             "read all your notes.") +
          "\n";
  text += "- " + Tr("After printing it, delete the file.") + "\n";
  return {{}, Tr("Mandu'a recovery sheet"), std::move(text)};
}

fs::path RecoverySheetPath() {
  const auto usual = pdf::UsualPath(Tr("Mandu'a recovery sheet"));
  auto path = usual;
  std::error_code ignored;
  for (int i = 2; fs::exists(path, ignored); ++i) {
    path = usual;
    path.replace_filename(usual.stem());
    path += " " + std::to_string(i);
    path += usual.extension();
  }
  return path;
}

void SaveRecoverySheet(pdf::Exporter& exporter, std::string_view key,
                       const fs::path& root, const fs::path& file) {
  std::error_code error;
  const auto folder = fs::weakly_canonical(file.parent_path(), error);
  const auto inside = folder.lexically_relative(fs::weakly_canonical(root));
  if (!error && !inside.empty() && *inside.begin() != "..") {
    throw std::runtime_error(
        Tr("Choose a place outside your notes, or the key would go wherever "
           "they do"));
  }
  pdf::Save(file, exporter.Export(RecoverySheet(key), pdf::Format()));
  fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write, error);
}

}  // namespace mandua
