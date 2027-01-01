#include "sync/reach.h"

#include <mandua_reach.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <stdexcept>

#include "mandua/language.h"
#include "mandua/sync/remote.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace mandua::sync {
namespace {

[[noreturn]] void Fail(const char* reason) {
  throw Unreachable(Tr("Cannot reach your always-on device"), reason);
}

// The library is loaded only by who needs it: it is large, and most of the time
// devices are at home.
class Library {
 public:
  static const Library& Get() {
    static const Library library;
    return library;
  }

  decltype(&mandua_reach_id) id = nullptr;
  decltype(&mandua_reach_serve) serve = nullptr;
  decltype(&mandua_reach_open) open = nullptr;
  decltype(&mandua_reach_state) state = nullptr;
  decltype(&mandua_reach_close) close = nullptr;

  [[nodiscard]] bool IsWhole() const {
    return id != nullptr && serve != nullptr && open != nullptr &&
           state != nullptr && close != nullptr;
  }

 private:
  // It is never unloaded, as it has threads of its own.
  Library() {
#ifdef _WIN32
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&Library::Get), &self);
    std::array<wchar_t, 32768> path = {};
    GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size()));
    const auto beside =
        std::filesystem::path(path.data()).parent_path() / "mandua_reach.dll";
    const HMODULE library = LoadLibraryW(beside.c_str());
    const auto find = [library](const char* name) {
      return library == nullptr
                 ? nullptr
                 : reinterpret_cast<void*>(GetProcAddress(library, name));
    };
#else
    constexpr const char* name = "libmandua_reach.so";
    Dl_info self = {};
    void* library = nullptr;
    if (dladdr(reinterpret_cast<void*>(&Library::Get), &self) != 0 &&
        self.dli_fname != nullptr) {
      const auto beside =
          std::filesystem::path(self.dli_fname).parent_path() / name;
      library = dlopen(beside.c_str(), RTLD_NOW | RTLD_LOCAL);
    }
#ifdef __ANDROID__
    // In an app it may be inside the package, where only its name finds it.
    if (library == nullptr) library = dlopen(name, RTLD_NOW | RTLD_LOCAL);
#endif
    const auto find = [library](const char* function) {
      return library == nullptr ? nullptr : dlsym(library, function);
    };
#endif
    id = reinterpret_cast<decltype(id)>(find("mandua_reach_id"));
    serve = reinterpret_cast<decltype(serve)>(find("mandua_reach_serve"));
    open = reinterpret_cast<decltype(open)>(find("mandua_reach_open"));
    state = reinterpret_cast<decltype(state)>(find("mandua_reach_state"));
    close = reinterpret_cast<decltype(close)>(find("mandua_reach_close"));
  }
};

const Library& Whole() {
  const auto& library = Library::Get();
  if (!library.IsWhole()) {
    Fail("libmandua_reach");
  }
  return library;
}

std::string Lines(const std::vector<std::string>& relays) {
  std::string lines;
  for (const auto& relay : relays) lines += relay + '\n';
  return lines;
}

// Tells whether an address without encryption stays in this computer.
bool IsOfThisComputer(std::string_view relay) {
  constexpr std::string_view start = "http://127.0.0.1:";
  if (!relay.starts_with(start)) return false;
  relay.remove_prefix(start.size());
  const auto port = relay.substr(0, relay.find_first_of("/?"));
  return !port.empty() &&
         port.find_first_not_of("0123456789") == std::string_view::npos;
}

}  // namespace

bool Reach::IsPossible() {
  return Library::Get().IsWhole();
}

std::string Reach::IdOf(std::string_view secret) {
  if (secret.size() != MANDUA_REACH_SECRET) {
    throw std::invalid_argument(Tr("Invalid key"));
  }
  std::array<char, MANDUA_REACH_ID> id = {};
  Whole().id(reinterpret_cast<const std::uint8_t*>(secret.data()), id.data());
  return id.data();
}

std::unique_ptr<Reach> Reach::Serve(std::string_view secret,
                                    const std::vector<std::string>& relays,
                                    const std::string& address) {
  if (secret.size() != MANDUA_REACH_SECRET) {
    throw std::invalid_argument(Tr("Invalid key"));
  }
  std::array<char, 256> error = {};
  auto* reach = Whole().serve(
      reinterpret_cast<const std::uint8_t*>(secret.data()),
      Lines(relays).c_str(), address.c_str(), error.data(), error.size());
  if (reach == nullptr) Fail(error.data());
  return std::unique_ptr<Reach>(new Reach(reach, 0));
}

std::unique_ptr<Reach> Reach::Open(const Away& away) {
  std::array<char, 256> error = {};
  std::uint16_t port = 0;
  auto* reach = Whole().open(away.id.c_str(), Lines(away.relays).c_str(), &port,
                             error.data(), error.size());
  if (reach == nullptr) Fail(error.data());
  return std::unique_ptr<Reach>(new Reach(reach, port));
}

Reach::~Reach() {
  Library::Get().close(reach_);
}

Reach::Way Reach::State() const {
  switch (Library::Get().state(reach_)) {
    case 2:
      return Way::kDirect;
    case 1:
      return Way::kRelay;
    default:
      return Way::kNone;
  }
}

bool AreRelays(const std::vector<std::string>& relays) {
  constexpr std::size_t longest = 200;
  return relays.size() <= kMostRelays &&
         std::all_of(relays.begin(), relays.end(), [](const auto& relay) {
           const bool here = IsOfThisComputer(relay);
           return relay.size() <= longest &&
                  // A name before the address would hide where it leads.
                  relay.substr(0, relay.find('?')).find('@') ==
                      std::string::npos &&
                  (here || relay.starts_with("https://")) &&
                  relay.size() > std::string_view("https://").size() &&
                  std::all_of(relay.begin(), relay.end(), [](char c) {
                    return c > ' ' && c < '\x7f' && c != '"' && c != '\\' &&
                           // What a connection code has around them.
                           c != ',' && c != '~';
                  });
         });
}

}  // namespace mandua::sync
