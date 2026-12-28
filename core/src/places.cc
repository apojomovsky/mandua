#include "mandua/places.h"

#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "mandua/language.h"

namespace mandua {
namespace {

std::optional<Places>& Current() {
  static std::optional<Places> places;
  return places;
}

std::filesystem::path FromEnvironment(const char* name) {
  const char* value = std::getenv(name);
  return value == nullptr ? std::filesystem::path() : value;
}

#ifndef _WIN32
std::string NameOfComputer() {
  char name[256] = {};
  return gethostname(name, sizeof(name) - 1) == 0 ? name : "";
}
#endif

}  // namespace

void SetPlaces(Places places) {
  Current() = std::move(places);
}

const Places& CurrentPlaces() {
  if (!Current()) throw std::logic_error(Tr("Nobody told where to keep files"));
  return *Current();
}

Places PlacesOfUser() {
  Places places;
#ifdef _WIN32
  places.home = FromEnvironment("USERPROFILE");
  places.config = FromEnvironment("APPDATA") / "mandua";
  places.state = FromEnvironment("LOCALAPPDATA") / "mandua";
  places.keeps_state = true;
  places.device_name = FromEnvironment("COMPUTERNAME").string();
  places.device_system = "Windows";
  return places;
#else
  places.home = FromEnvironment("HOME");
  const auto config = FromEnvironment("XDG_CONFIG_HOME");
  const auto state = FromEnvironment("XDG_STATE_HOME");
  places.config =
      (config.is_absolute() ? config : places.home / ".config") / "mandua";
  places.state =
      (state.is_absolute() ? state : places.home / ".local" / "state") /
      "mandua";
  places.device_name = NameOfComputer();
  places.device_system = "Linux";
  places.shown_notes = FromEnvironment("MANDUA_HOST_NOTES");
  places.shown_home = FromEnvironment("MANDUA_HOST_HOME");
  // A container only keeps the folder it was given.
  places.keeps_state =
      places.shown_notes.empty() || std::getenv("XDG_STATE_HOME") != nullptr;
  return places;
#endif
}

}  // namespace mandua
