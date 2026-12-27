#include "pdf/pdf_command.h"

#include <fstream>
#include <iterator>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <system_error>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown_store.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/wiki_links.h"

namespace mandua {
namespace {

namespace fs = std::filesystem;

constexpr const char* kUsage = Mark(
    R"(Exports a note as a PDF file.

  mandua pdf <note> [file]   To that file or folder; - is standard output
      --for <what>           page, phone, or custom: .mandua/pdf.json in the
                             notes; the last one chosen if it is left out
      --format <file>        Another format, as that file
      --force                Replace the file if it exists
      --notes <folder>       Notes other than those of mandua folder
  mandua pdf --defaults      Print a format to start from

The note is its name or a Markdown file of any folder.
)");

struct Request {
  std::vector<std::string> names;
  std::string notes;
  std::string format;
  std::string profile;
  bool force = false;
  bool defaults = false;
};

std::string ReadWhole(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error(Tr("Cannot read {0}", ShortPath(path)));
  }
  return {std::istreambuf_iterator<char>(input), {}};
}

// The notes that a file is in, or its folder if they are not of the program.
fs::path RootOf(const fs::path& file) {
  std::error_code ignored;
  for (auto folder = file.parent_path();; folder = folder.parent_path()) {
    if (fs::is_directory(folder / ".mandua", ignored)) return folder;
    if (folder == folder.parent_path()) return file.parent_path();
  }
}

std::string Utf8(const fs::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

pdf::Source FromFile(const fs::path& file) {
  pdf::Source source;
  source.root = RootOf(file);
  source.id = Utf8(file.lexically_relative(source.root).replace_extension());
  source.text = ReadWhole(file);
  return source;
}

pdf::Source Find(const std::string& name, const std::string& notes) {
  const auto file = PathFromUtf8(name);
  std::error_code ignored;
  if (file.extension() == ".md" && notes.empty() &&
      fs::is_regular_file(file, ignored)) {
    return FromFile(fs::absolute(file).lexically_normal());
  }
  pdf::Source source;
  source.root = notes.empty() ? NotesFolder() : fs::absolute(notes);
  if (!fs::is_directory(source.root, ignored)) {
    throw std::runtime_error(
        Tr("There is no folder {0}", ShortPath(source.root)));
  }
  const MarkdownStore store(source.root);
  auto wanted = name;
  if (wanted.ends_with(".md")) wanted.resize(wanted.size() - 3);
  const auto id = LinkResolver(store.List()).Resolve("", wanted);
  const auto text = id ? store.Read(*id) : std::nullopt;
  if (!text) throw std::runtime_error(Tr("Note not found: {0}", name));
  source.id = *id;
  source.text = *text;
  return source;
}

// Empty if the words make no sense, with the reason told.
std::optional<Request> Understand(const std::vector<std::string>& words,
                                  std::ostream& messages) {
  Request request;
  const auto wrong = [&](const std::string& what) {
    messages << "mandua: " << what << '\n';
    return std::nullopt;
  };
  for (std::size_t i = 0; i < words.size(); ++i) {
    const auto& word = words[i];
    if (word == "--force") {
      request.force = true;
    } else if (word == "--defaults") {
      request.defaults = true;
    } else if (word == "--format" || word == "--notes" || word == "--for") {
      if (++i == words.size()) return wrong(Tr("{0} needs a value", word));
      auto& value = word == "--format"  ? request.format
                    : word == "--notes" ? request.notes
                                        : request.profile;
      value = words[i];
    } else if (word.starts_with("--")) {
      return wrong(Tr("there is no option {0}", word));
    } else {
      request.names.push_back(word);
    }
  }
  const auto least = request.defaults ? 0U : 1U;
  const auto most = request.defaults ? 0U : 2U;
  if (request.names.size() < least || request.names.size() > most) {
    messages << Tr(kUsage);
    return std::nullopt;
  }
  return request;
}

int Export(const Request& request, const std::vector<fs::path>& fonts,
           std::ostream& output, std::ostream& messages) {
  const auto source = Find(request.names[0], request.notes);
  const bool whole = request.names.size() == 2 && request.names[1] == "-";
  const auto file = whole ? fs::path()
                    : request.names.size() == 2
                        ? pdf::PathOf(request.names[1], source.id)
                        : pdf::UsualPath(source.id);
  std::error_code ignored;
  if (!whole && !request.force && fs::exists(file, ignored)) {
    throw std::runtime_error(
        Tr("{0} exists; --force replaces it", ShortPath(file)));
  }
  const auto profile = request.profile.empty()
                           ? pdf::LastProfile(source.root)
                           : pdf::ProfileOf(request.profile);
  const auto format = request.format.empty()
                          ? pdf::FormatOf(profile, source.root)
                          : pdf::ReadFormat(ReadWhole(request.format));
  const auto document = pdf::Exporter(fonts).Export(source, format);
  for (const auto& problem : document.problems) messages << problem << '\n';
  if (whole) {
    output << document.bytes << std::flush;
    if (!output) throw std::runtime_error(Tr("Cannot write standard output"));
    return 0;
  }
  pdf::Save(file, document);
  output << Trn(static_cast<std::size_t>(document.pages), "{1}, 1 page",
                "{1}, {0} pages", ShortPath(file))
         << '\n';
  return 0;
}

}  // namespace

int PdfCommand(const std::vector<std::string>& words,
               const std::vector<fs::path>& fonts, std::ostream& output,
               std::ostream& messages) {
  if (words.size() == 1 &&
      (words[0] == "help" || words[0] == "--help" || words[0] == "-h")) {
    output << Tr(kUsage);
    return 0;
  }
  const auto request = Understand(words, messages);
  if (!request) return 2;
  if (request->defaults) {
    output << pdf::UsualFormat();
    return 0;
  }
  try {
    return Export(*request, fonts, output, messages);
  } catch (const std::exception& error) {
    messages << "mandua: " << error.what() << '\n';
    return 1;
  }
}

}  // namespace mandua
