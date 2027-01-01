#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>

#include <catch2/catch_translate_exception.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include "mandua/places.h"
#include "mandua/sync/remote.h"

#include "test_directory.h"

namespace {

// Every test has a home directory of its own, so none sees the preferences or
// connections of another, nor those of whoever runs them.
class OwnHome : public Catch::EventListenerBase {
 public:
  using EventListenerBase::EventListenerBase;

  // Also for each section, as the test starts again for it.
  void testCasePartialStarting(const Catch::TestCaseInfo& /*info*/,
                               std::uint64_t /*part*/) override {
    home_ = std::make_unique<TemporaryDirectory>();
#ifdef _WIN32
    for (const wchar_t* name : {L"USERPROFILE", L"APPDATA", L"LOCALAPPDATA"}) {
      _wputenv_s(name, home_->Path().c_str());
    }
#else
    setenv("HOME", home_->Path().c_str(), 1);
    unsetenv("XDG_CONFIG_HOME");
    unsetenv("XDG_STATE_HOME");
#endif
    mandua::SetPlaces(mandua::PlacesOfUser());
  }
  void testCasePartialEnded(const Catch::TestCaseStats& /*stats*/,
                            std::uint64_t /*part*/) override {
    home_.reset();
  }

 private:
  std::unique_ptr<TemporaryDirectory> home_;
};

CATCH_REGISTER_LISTENER(OwnHome)

}  // namespace

// What the library said is not for people, but it tells why a test failed.
CATCH_TRANSLATE_EXCEPTION(const mandua::sync::Unreachable& error) {
  return std::string(error.what()) + " (" + error.Detail() + ")";
}
