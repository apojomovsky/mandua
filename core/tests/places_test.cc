#include "mandua/places.h"

#include <cstdlib>

#include <catch2/catch_test_macros.hpp>

#include "mandua/notes_folder.h"

#ifndef _WIN32
namespace {

// Sets variables until the end of the test.
class Variable {
 public:
  Variable(const char* name, const char* value) : name_(name) {
    setenv(name, value, 1);
  }
  ~Variable() { unsetenv(name_); }
  Variable(const Variable&) = delete;
  Variable& operator=(const Variable&) = delete;

 private:
  const char* name_;
};

}  // namespace

TEST_CASE("places of a user follow the XDG folders") {
  setenv("HOME", "/home/ana", 1);
  auto places = mandua::PlacesOfUser();
  CHECK(places.config == "/home/ana/.config/mandua");
  CHECK(places.state == "/home/ana/.local/state/mandua");
  CHECK(places.home == "/home/ana");
  CHECK(places.keeps_state);
  const Variable config("XDG_CONFIG_HOME", "/etc/ana");
  // Those that are not absolute have to be ignored.
  const Variable state("XDG_STATE_HOME", "state");
  places = mandua::PlacesOfUser();
  CHECK(places.config == "/etc/ana/mandua");
  CHECK(places.state == "/home/ana/.local/state/mandua");
}

TEST_CASE("a container keeps only the state it was given a place for") {
  const Variable notes("MANDUA_HOST_NOTES", "/home/ana/notes");
  const Variable home("MANDUA_HOST_HOME", "/home/ana");
  const auto places = mandua::PlacesOfUser();
  CHECK_FALSE(places.keeps_state);
  CHECK(places.shown_notes == "/home/ana/notes");
  CHECK(places.shown_home == "/home/ana");
  const Variable state("XDG_STATE_HOME", "/state");
  CHECK(mandua::PlacesOfUser().keeps_state);
}

#else

TEST_CASE("places of a user are those of Windows") {
  _wputenv_s(L"USERPROFILE", L"C:\\Users\\Añá");
  _wputenv_s(L"APPDATA", L"C:\\Users\\Añá\\Roaming");
  _wputenv_s(L"LOCALAPPDATA", L"C:\\Users\\Añá\\Local");
  const auto places = mandua::PlacesOfUser();
  CHECK(places.home == L"C:\\Users\\Añá");
  CHECK(places.config == L"C:\\Users\\Añá\\Roaming\\mandua");
  CHECK(places.state == L"C:\\Users\\Añá\\Local\\mandua");
  CHECK(places.keeps_state);
}

#endif

TEST_CASE("the core keeps things where the program says") {
  mandua::Places places;
  places.config = "/data/app/config";
  places.home = "/data/app";
  mandua::SetPlaces(places);
  CHECK(mandua::ConfigPath() == "/data/app/config/config");
  CHECK(mandua::NotesFolder() == "/data/app/mandua-notes");
}
