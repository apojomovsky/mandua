#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/commands.h"
#include "mandua/language.h"
#include "mandua/settings.h"
#include "mandua/workspace.h"

#include "english_in.h"
#include "terminal/tui.h"
#include "test_directory.h"

namespace {

using ftxui::Event;

std::string Draw(const ftxui::Component& tui, int columns) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(columns),
                                      ftxui::Dimension::Fixed(24));
  ftxui::Render(screen, tui->Render());
  std::string text;
  for (int y = 0; y < screen.dimy(); ++y) {
    std::string row;
    for (int x = 0; x < screen.dimx(); ++x) {
      const auto& glyph = screen.PixelAt(x, y).character;
      row += glyph.empty() ? " " : glyph;
    }
    row.erase(row.find_last_not_of(' ') + 1);
    text += row + '\n';
  }
  return text;
}

// The two rows of keys at the bottom, without the frame around them.
std::string Keys(const std::string& screen) {
  std::istringstream rows(screen);
  std::string row;
  std::string keys;
  for (int y = 0; std::getline(rows, row); ++y) {
    if (y != 21 && y != 22) continue;
    // A key may touch the frame.
    if (row.ends_with("│")) row.erase(row.rfind("│"));
    std::istringstream words(row);
    for (std::string word; words >> word;) {
      if (word != "│") keys += word + ' ';
    }
  }
  // They are shorter where there is less room.
  for (std::size_t at = 0; (at = keys.find("Ctrl+")) != std::string::npos;) {
    keys.replace(at, 5, "^");
  }
  return keys;
}

}  // namespace

TEST_CASE("every screen of the terminal app is in Spanish, and fits") {
  const TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::filesystem::create_directories(temporary.Path() / "trabajo");
  std::ofstream(temporary.Path() / "trabajo" / "Plan.md")
      << "# Plan\n\n- [ ] uno\n\n```mermaid\nflowchart TD\nA-->B\n```\n\n"
         "```mermaid\nflowchart TD\nC-->D\n```\n";
  const Speaking spanish("es");
  auto tui = mandua::MakeTui(workspace, [] {});

  const auto look = [&](const std::string& expected) {
    const auto screen = Draw(tui, 80);
    INFO(screen);
    CHECK(screen.find(expected) != std::string::npos);
    CHECK(EnglishIn(screen).empty());
    // With more room there is nothing more to read.
    CHECK(Keys(screen) == Keys(Draw(tui, 160)));
  };
  const auto type = [&](const std::string& text) {
    for (const char c : text) tui->OnEvent(Event::Character(c));
  };
  const auto command = [&](mandua::CommandId id) {
    type(">");
    tui->OnEvent(Event::Character(mandua::Tr(mandua::CommandTitle(id))));
    tui->OnEvent(Event::Return);
  };

  SECTION("the list") {
    look("renombrar");
    tui->OnEvent(Event::ArrowUp);
    look("plegar");
    tui->OnEvent(Event::ArrowDown);
    type("p");
    look("texto");
    type("p");
    type("/zz");
    look("No se encontraron notas");
  }
  SECTION("the names") {
    type("n");
    look("Nueva nota:");
    tui->OnEvent(Event::Escape);
    type("f");
    look("Nueva carpeta:");
    tui->OnEvent(Event::Escape);
    type("r");
    look("Nuevo nombre:");
  }
  SECTION("the trash answers to the letter it shows") {
    tui->OnEvent(Event::ArrowUp);
    type("d");
    look("¿Mover \"trabajo\" con 1 nota a la papelera? (s/N)");
    type("s");
    CHECK(workspace.Notes().empty());
    look("Se movió a la papelera: trabajo");
  }
  SECTION("the settings, where the language changes at once") {
    type(",");
    look("Modo Vim");
    look("Ancho de tabulación");
    look("más abajo");
    // Above the server.
    for (int i = 0; i < 30; ++i) tui->OnEvent(Event::ArrowDown);
    tui->OnEvent(Event::ArrowUp);
    look("Solo manualmente");
    for (int i = 0; i < 30; ++i) tui->OnEvent(Event::ArrowUp);
    look("Idioma");
    tui->OnEvent(Event::ArrowRight);
    CHECK(Draw(tui, 80).find("Language") != std::string::npos);
    CHECK(mandua::LoadSettings(temporary.Path()).language == "en");
    tui->OnEvent(Event::ArrowRight);
    look("Español");
    CHECK(mandua::LoadSettings(temporary.Path()).language == "es");
  }
  SECTION("the form for a date, and what is due") {
    tui->OnEvent(Event::CtrlE);
    look("Este fin de semana");
    look("Hora");
    tui->OnEvent(Event::Return);
    look("Hoy");
    tui->OnEvent(Event::CtrlG);
    look("marcar");
    type("a");
    look("Nueva tarea:");
    type("Regar");
    tui->OnEvent(Event::Return);
    look("Regar");
  }
  SECTION("the menus") {
    tui->OnEvent(Event::F10);
    look("Archivo  Edición  Formato  Ver  Ir  Dispositivos  Ayuda");
    for (int i = 0; i < 7; ++i) {
      tui->OnEvent(Event::ArrowRight);
      look("Archivo");
    }
    look("Restaurar lo último eliminado");
  }
  SECTION("the palette") {
    type(">");
    look("Nueva nota");
    type("dividir");
    look("Dividir a la derecha");
    tui->OnEvent(Event::Escape);
    tui->OnEvent(Event::CtrlP);
    type("nada");
    look("Crear \"nada\"");
  }
  SECTION("a note") {
    tui->OnEvent(Event::Return);
    look("Guardado");
    type("x");
    look("Sin guardar");
    tui->OnEvent(Event::CtrlF);
    look("Buscar:");
    tui->OnEvent(Event::Escape);
    tui->OnEvent(Event::CtrlT);
    look("subtítulo");
    tui->OnEvent(Event::Escape);
    tui->OnEvent(Event::Escape);
    look("NAVEGAR");
    tui->OnEvent(Event::Escape);
    type("l");
    look("Enlazada desde");
    tui->OnEvent(Event::Escape);
    command(mandua::CommandId::kDiagrams);
    look("Diagrama 1 de 2");
  }
  SECTION("the setup and the rest") {
    command(mandua::CommandId::kSetUpSync);
    look("Conecta tu dispositivo siempre encendido");
    tui->OnEvent(Event::Escape);
    command(mandua::CommandId::kAbout);
    look("Bibliotecas");
    tui->OnEvent(Event::Escape);
    command(mandua::CommandId::kVim);
    look("Modo Vim: sí");
  }
}

TEST_CASE("an empty folder is welcomed in Spanish") {
  const TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const Speaking spanish("es");
  const auto tui = mandua::MakeTui(workspace, [] {});
  const auto screen = Draw(tui, 80);
  INFO(screen);
  CHECK(screen.find("Empezar aquí") != std::string::npos);
  CHECK(EnglishIn(screen).empty());
}
