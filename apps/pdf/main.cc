#include <exception>
#include <filesystem>
#include <iostream>

#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/places.h"
#include "mandua/settings.h"

#include "pdf/pdf_command.h"

int main(int argc, char** argv) {
  try {
    mandua::SetPlaces(mandua::PlacesOfUser());
    const std::vector<std::string> words(argv + 1, argv + argc);
    // A program that takes the document may also read what is said.
    const bool piped = !words.empty() && words.back() == "-";
    mandua::Speak(piped ? "en"
                        : mandua::LoadSettings(mandua::NotesFolder()).language);
    const auto folder =
        std::filesystem::read_symlink("/proc/self/exe").parent_path();
    return mandua::PdfCommand(words, mandua::pdf::FontsOf(folder), std::cout,
                              std::cerr);
  } catch (const std::exception& error) {
    std::cerr << "mandua: " << error.what() << '\n';
    return 1;
  }
}
