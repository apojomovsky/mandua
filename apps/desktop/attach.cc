// Getting images and other files into notes.
#include <wx/clipbrd.h>
#include <wx/datetime.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/mstream.h>
#include <wx/utils.h>

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "mandua/files.h"

#include "desktop/language.h"
#include "desktop/main_frame.h"

namespace mandua::gui {
namespace {

std::string Contents(const wxString& file) {
  const auto path = PathFromUtf8(file.utf8_string());
  if (!std::filesystem::is_regular_file(path)) {
    throw std::runtime_error(
        mandua::Tr("Not a file the app can see: {0} (add its folder to FILES)",
                   file.utf8_string()));
  }
  if (std::filesystem::file_size(path) > kMaxAttachmentBytes) {
    throw std::runtime_error(mandua::Tr("Attachments are limited to 32 MiB"));
  }
  std::ifstream input(path, std::ios::binary);
  std::string bytes{std::istreambuf_iterator<char>(input), {}};
  if (!input) {
    throw std::runtime_error(mandua::Tr("Cannot read {0}", file.utf8_string()));
  }
  return bytes;
}

}  // namespace

void MainFrame::Insert(Document& document, const std::string& markdown) {
  document.Text().ReplaceSelection(
      wxString::FromUTF8(markdown.data(), markdown.size()));
  document.Focus();
}

void MainFrame::AttachFiles(Document& document, const wxArrayString& files) {
  Guard([&] {
    if (document.Session().ReadOnly()) {
      throw std::runtime_error(mandua::Tr("This note is read-only"));
    }
    std::string markdown;
    for (const auto& file : files) {
      const auto name = wxFileName(file).GetFullName().utf8_string();
      if (!markdown.empty()) markdown += "\n";
      markdown +=
          workspace_.Attach(document.Id(), name, Contents(file)).markdown;
    }
    Insert(document, markdown);
  });
}

bool MainFrame::PasteAttachment(Document& document) {
  wxArrayString files;
  wxBitmap picture;
  if (!wxTheClipboard->Open()) return false;
  if (wxTheClipboard->IsSupported(wxDF_FILENAME)) {
    wxFileDataObject data;
    if (wxTheClipboard->GetData(data)) files = data.GetFilenames();
  } else if (wxTheClipboard->IsSupported(wxDF_BITMAP) &&
             !wxTheClipboard->IsSupported(wxDF_UNICODETEXT)) {
    wxBitmapDataObject data;
    if (wxTheClipboard->GetData(data)) picture = data.GetBitmap();
  }
  wxTheClipboard->Close();

  if (!files.empty()) {
    AttachFiles(document, files);
    return true;
  }
  if (!picture.IsOk()) return false;
  Guard([&] {
    if (document.Session().ReadOnly()) {
      throw std::runtime_error(mandua::Tr("This note is read-only"));
    }
    wxMemoryOutputStream png;
    if (!picture.ConvertToImage().SaveFile(png, wxBITMAP_TYPE_PNG)) {
      throw std::runtime_error(mandua::Tr("Cannot read the picture"));
    }
    std::string bytes(png.GetSize(), '\0');
    png.CopyTo(bytes.data(), bytes.size());
    const auto name =
        "image-" + wxDateTime::Now().Format("%Y%m%d-%H%M%S") + ".png";
    Insert(
        document,
        workspace_.Attach(document.Id(), name.utf8_string(), bytes).markdown);
  });
  return true;
}

void MainFrame::InsertFileCommand() {
  auto* document = Editable();
  if (document == nullptr) return;
  wxString folder;
  wxGetEnv("MANDUA_FILES", &folder);
  wxFileDialog dialog(this, Tr("Insert File"), folder, "",
                      Tr("All files") + "|*",
                      wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
  if (dialog.ShowModal() != wxID_OK) return;
  wxArrayString files;
  dialog.GetPaths(files);
  AttachFiles(*document, files);
}

}  // namespace mandua::gui
