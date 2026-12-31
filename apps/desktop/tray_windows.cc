// The icon beside the clock of Windows, and finding the app that has it.
#include <wx/app.h>
#include <wx/control.h>
#include <wx/menu.h>
#include <wx/taskbar.h>

#include <functional>
#include <string>
#include <system_error>
#include <utility>

#include "mandua/language.h"

#include "desktop/logo.h"
#include "desktop/tray.h"

// Last, as it calls macros what others use as names.
#include <windows.h>

namespace mandua::gui {
namespace {

constexpr wchar_t kListener[] = L"mandua-listener";
// Tells our messages from any other of the same kind.
constexpr ULONG_PTR kShow = 0x6d616e64;

// The same for every way of writing the folder. Windows compares names of
// windows as those of files, whatever their case.
std::wstring NameOf(const std::filesystem::path& root) {
  std::error_code ignored;
  const auto whole = std::filesystem::weakly_canonical(root, ignored);
  return (ignored ? root : whole).wstring();
}

LRESULT CALLBACK Hear(HWND window, UINT message, WPARAM first, LPARAM second) {
  if (message == WM_COPYDATA) {
    const auto* sent = reinterpret_cast<const COPYDATASTRUCT*>(second);
    const auto* open = reinterpret_cast<const Listener::Open*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (sent->dwData != kShow || open == nullptr) return FALSE;
    (*open)(std::string(static_cast<const char*>(sent->lpData), sent->cbData));
    return TRUE;
  }
  return DefWindowProcW(window, message, first, second);
}

}  // namespace

class Tray::Impl : public wxTaskBarIcon {
 public:
  Impl(Handlers handlers, std::string state)
      : handlers_(std::move(handlers)), state_(std::move(state)) {
    Draw();
    Bind(wxEVT_TASKBAR_LEFT_UP, [this](wxTaskBarIconEvent&) {
      Later(handlers_.open);
    });
  }

  void Tell(std::string state) {
    if (state == state_) return;
    state_ = std::move(state);
    Draw();
  }

 protected:
  wxMenu* CreatePopupMenu() override {
    auto* menu = new wxMenu;
    const auto add = [&](const std::string& text, std::function<void()> run) {
      auto* row = menu->Append(
          wxID_ANY, wxControl::EscapeMnemonics(wxString::FromUTF8(text)));
      if (!run) return row->Enable(false);
      menu->Bind(
          wxEVT_MENU,
          [run = std::move(run)](wxCommandEvent&) {
            Later(run);
          },
          row->GetId());
    };
    add(Tr("Open Mandu'a"), handlers_.open);
    add(state_, {});
    menu->AppendSeparator();
    add(Tr("Quit"), handlers_.quit);
    return menu;
  }

 private:
  // It may destroy this, which is answering a message.
  static void Later(const std::function<void()>& run) {
    wxTheApp->CallAfter(run);
  }

  void Draw() {
    const wxSize size(GetSystemMetrics(SM_CXSMICON),
                      GetSystemMetrics(SM_CYSMICON));
    SetIcon(LogoIcons().GetIcon(size),
            "Mandu'a\n" + wxString::FromUTF8(state_));
  }

  const Handlers handlers_;
  std::string state_;
};

Tray::Tray(Handlers handlers, const std::string& state)
    : impl_(std::make_unique<Impl>(std::move(handlers), state)) {}

Tray::~Tray() = default;

void Tray::Tell(const std::string& state) {
  impl_->Tell(state);
}

Listener::Listener(const std::filesystem::path& root, Open open)
    : open_(std::move(open)) {
  const HINSTANCE program = GetModuleHandleW(nullptr);
  WNDCLASSW kind = {};
  kind.lpfnWndProc = Hear;
  kind.hInstance = program;
  kind.lpszClassName = kListener;
  // It fails if there is one already, which is the same.
  RegisterClassW(&kind);
  // One that only gets messages, and is never seen.
  const HWND window =
      CreateWindowExW(0, kListener, NameOf(root).c_str(), 0, 0, 0, 0, 0,
                      HWND_MESSAGE, nullptr, program, nullptr);
  if (window == nullptr) return;
  SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&open_));
  window_ = window;
}

Listener::~Listener() {
  if (window_ != nullptr) DestroyWindow(static_cast<HWND>(window_));
}

std::unique_ptr<Claim> Claim::Take(const std::filesystem::path& root) {
  // Names of these cannot have the bars of a path.
  std::wstring name = NameOf(root);
  CharLowerW(name.data());
  name = L"Local\\mandua-" + std::to_wstring(std::hash<std::wstring>{}(name));
  const HANDLE mutex = CreateMutexW(nullptr, FALSE, name.c_str());
  if (mutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(mutex);
    return nullptr;
  }
  return std::unique_ptr<Claim>(
      new Claim(reinterpret_cast<std::intptr_t>(mutex)));
}

Claim::~Claim() {
  if (held_ != 0) CloseHandle(reinterpret_cast<HANDLE>(held_));
}

bool ShowsTray() {
  return true;
}

bool ShowOpenApp(const std::filesystem::path& root, const std::string& tag) {
  const HWND window =
      FindWindowExW(HWND_MESSAGE, nullptr, kListener, NameOf(root).c_str());
  if (window == nullptr) return false;
  // Only the program that the user has just started may come to the front, and
  // it lets the other one do so.
  DWORD process = 0;
  GetWindowThreadProcessId(window, &process);
  AllowSetForegroundWindow(process);
  std::string sent = tag;
  COPYDATASTRUCT data = {};
  data.dwData = kShow;
  data.cbData = static_cast<DWORD>(sent.size());
  data.lpData = sent.data();
  DWORD_PTR heard = FALSE;
  // One that does not answer is of no use.
  constexpr UINT patience = 5000;
  return SendMessageTimeoutW(window, WM_COPYDATA, 0,
                             reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG,
                             patience, &heard) != 0 &&
         heard != FALSE;
}

}  // namespace mandua::gui
