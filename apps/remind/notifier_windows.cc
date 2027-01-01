// The notifications of Windows, while the app runs.

#include <windows.h>
//
#include <roapi.h>
#include <windows.data.xml.dom.h>
#include <windows.ui.notifications.h>
#include <winstring.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <ctime>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "mandua/language.h"
#include "mandua/reminders.h"
#include "mandua/settings.h"

#include "remind/notifier.h"

namespace mandua::remind {
namespace {

namespace fs = std::filesystem;
namespace toast = ABI::Windows::UI::Notifications;
namespace xml = ABI::Windows::Data::Xml::Dom;
using Microsoft::WRL::ComPtr;

constexpr wchar_t kWindow[] = L"mandua-reminders";
// What Windows knows the app by. The installer takes it away.
constexpr wchar_t kApp[] = L"apojomovsky.Mandua";
constexpr wchar_t kAppKey[] =
    LR"(Software\Classes\AppUserModelId\apojomovsky.Mandua)";
// Something in the folder changed.
constexpr UINT kChanged = WM_APP;
// Somebody touched a notification. It brings a text, to be deleted.
constexpr UINT kTouched = WM_APP + 1;
enum Timer : UINT_PTR { kPause = 1, kNext };
// Many files may change together, and looking at thousands of notes would be
// felt while typing.
constexpr UINT kPauseLength = 3000;
// A timer does not count while the computer sleeps, nor sees that the clock or
// the zone changed. So it never waits for longer.
constexpr std::chrono::milliseconds kLongest{60000};
constexpr std::chrono::minutes kRetry{5};

void Must(HRESULT result) {
  if (SUCCEEDED(result)) return;
  throw std::runtime_error("Windows does not show notifications: " +
                           std::to_string(static_cast<unsigned long>(result)));
}

std::wstring Wide(const std::string& text) {
  const auto size = static_cast<int>(text.size());
  std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(
                        CP_UTF8, 0, text.data(), size, nullptr, 0)),
                    L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(),
                      static_cast<int>(wide.size()));
  return wide;
}

// A text as Windows wants it.
class Name {
 public:
  explicit Name(std::wstring_view text) {
    Must(WindowsCreateString(text.data(), static_cast<UINT32>(text.size()),
                             &text_));
  }
  ~Name() { WindowsDeleteString(text_); }
  Name(const Name&) = delete;
  Name& operator=(const Name&) = delete;
  HSTRING Get() const { return text_; }

 private:
  HSTRING text_ = nullptr;
};

template <typename T>
ComPtr<T> Factory(const wchar_t* name) {
  ComPtr<T> factory;
  Must(
      RoGetActivationFactory(Name(name).Get(), __uuidof(T),
                             reinterpret_cast<void**>(factory.GetAddressOf())));
  return factory;
}

std::string Escaped(const std::string& text) {
  std::string escaped;
  for (const char c : text) {
    switch (c) {
      case '&':
        escaped += "&amp;";
        break;
      case '<':
        escaped += "&lt;";
        break;
      case '>':
        escaped += "&gt;";
        break;
      case '"':
        escaped += "&quot;";
        break;
      default:
        // Others like these cannot be in XML.
        escaped += static_cast<unsigned char>(c) < ' ' && c != '\n' ? ' ' : c;
    }
  }
  return escaped;
}

// The window that hears, unless it is gone.
using Ear = std::shared_ptr<std::atomic<HWND>>;

using Heard =
    ABI::Windows::Foundation::ITypedEventHandler<toast::ToastNotification*,
                                                 IInspectable*>;

// Windows calls it from a thread of its own.
class Touch final : public Heard, public IAgileObject {
 public:
  explicit Touch(Ear ear) : ear_(std::move(ear)) {}
  virtual ~Touch() = default;

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** result) override {
    if (id == __uuidof(IUnknown) || id == __uuidof(Heard)) {
      *result = static_cast<Heard*>(this);
    } else if (id == __uuidof(IAgileObject)) {
      *result = static_cast<IAgileObject*>(this);
    } else {
      *result = nullptr;
      return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++uses_; }
  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG left = --uses_;
    if (left == 0) delete this;
    return left;
  }
  HRESULT STDMETHODCALLTYPE Invoke(toast::IToastNotification*,
                                   IInspectable* values) override {
    ComPtr<toast::IToastActivatedEventArgs> touched;
    if (values == nullptr ||
        FAILED(values->QueryInterface(
            __uuidof(toast::IToastActivatedEventArgs),
            reinterpret_cast<void**>(touched.GetAddressOf())))) {
      return S_OK;
    }
    HSTRING text = nullptr;
    if (FAILED(touched->get_Arguments(&text))) return S_OK;
    UINT32 size = 0;
    const wchar_t* letters = WindowsGetStringRawBuffer(text, &size);
    // All of it was written here, and is ASCII.
    auto sent = std::make_unique<std::string>(letters, letters + size);
    WindowsDeleteString(text);
    if (PostMessageW(*ear_, kTouched, 0,
                     reinterpret_cast<LPARAM>(sent.get())) != 0) {
      static_cast<void>(sent.release());
    }
    return S_OK;
  }

 private:
  const Ear ear_;
  std::atomic<ULONG> uses_ = 1;
};

// Tells Windows the name and the picture of the app. The one of the start menu
// is not enough, and there may be none.
void Introduce() {
  std::array<wchar_t, 32768> program = {};
  GetModuleFileNameW(nullptr, program.data(),
                     static_cast<DWORD>(program.size()));
  const auto picture =
      (fs::path(program.data()).parent_path() / "mandua.png").wstring();
  const auto set = [](const wchar_t* name, std::wstring_view value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kAppKey, name, REG_SZ, value.data(),
                    static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
  };
  set(L"DisplayName", L"Mandu'a");
  set(L"IconUri", picture);
}

// Follows a folder with all that is in it.
class Watcher {
 public:
  Watcher(const fs::path& folder, HWND window) : window_(window) {
    folder_ =
        CreateFileW(folder.c_str(), FILE_LIST_DIRECTORY,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (folder_ == INVALID_HANDLE_VALUE) return;
    asked_.hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    RegisterWaitForSingleObject(
        &waiting_, asked_.hEvent,
        [](void* self, BOOLEAN) {
          PostMessageW(static_cast<Watcher*>(self)->window_, kChanged, 0, 0);
        },
        this, INFINITE, WT_EXECUTEDEFAULT);
    Ask();
  }

  ~Watcher() {
    if (folder_ == INVALID_HANDLE_VALUE) return;
    // It must not write to what is gone.
    DWORD size = 0;
    if (asking_ && CancelIoEx(folder_, &asked_) != 0) {
      GetOverlappedResult(folder_, &asked_, &size, TRUE);
    }
    if (waiting_ != nullptr) UnregisterWaitEx(waiting_, INVALID_HANDLE_VALUE);
    CloseHandle(folder_);
    CloseHandle(asked_.hEvent);
  }

  Watcher(const Watcher&) = delete;
  Watcher& operator=(const Watcher&) = delete;

  // Whether what changed may be a note or the settings, and not what the app
  // remembers.
  bool Matters() {
    DWORD size = 0;
    if (!asking_ || GetOverlappedResult(folder_, &asked_, &size, FALSE) == 0) {
      return false;
    }
    // With none, there were too many to tell.
    bool matters = size == 0;
    const BYTE* at = changes_.data();
    while (size != 0) {
      const auto* change = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(at);
      const std::wstring_view name(change->FileName,
                                   change->FileNameLength / sizeof(wchar_t));
      matters =
          matters || !name.starts_with(L'.') || name == LR"(.mandua\settings)";
      if (change->NextEntryOffset == 0) break;
      at += change->NextEntryOffset;
    }
    Ask();
    return matters;
  }

 private:
  void Ask() {
    asking_ = ReadDirectoryChangesW(folder_, changes_.data(),
                                    static_cast<DWORD>(changes_.size()), TRUE,
                                    FILE_NOTIFY_CHANGE_FILE_NAME |
                                        FILE_NOTIFY_CHANGE_DIR_NAME |
                                        FILE_NOTIFY_CHANGE_LAST_WRITE,
                                    nullptr, &asked_, nullptr) != 0;
  }

  const HWND window_;
  HANDLE folder_ = INVALID_HANDLE_VALUE;
  HANDLE waiting_ = nullptr;
  OVERLAPPED asked_ = {};
  bool asking_ = false;
  alignas(DWORD) std::array<BYTE, 16384> changes_ = {};
};

}  // namespace

class Notifier::Impl {
 public:
  Impl(Workspace& workspace, Handlers handlers)
      : workspace_(workspace),
        reminders_(workspace),
        handlers_(std::move(handlers)),
        // Each folder of notes numbers its own.
        group_(std::to_wstring(std::hash<std::wstring>{}(
            fs::absolute(workspace.Root()).wstring()))) {
    const HINSTANCE program = GetModuleHandleW(nullptr);
    WNDCLASSW kind = {};
    kind.lpfnWndProc = Hear;
    kind.hInstance = program;
    kind.lpszClassName = kWindow;
    // It fails if there is one already, which is the same.
    RegisterClassW(&kind);
    // One that only gets messages, and is never seen.
    window_ = CreateWindowExW(0, kWindow, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                              nullptr, program, nullptr);
    if (window_ == nullptr) return;
    SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    ear_ = std::make_shared<std::atomic<HWND>>(window_);
    Introduce();
    watcher_ = std::make_unique<Watcher>(workspace.Root(), window_);
    Soon();
  }

  ~Impl() {
    watcher_.reset();
    if (window_ == nullptr) return;
    *ear_ = nullptr;
    DestroyWindow(window_);
  }

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  void Soon() const { SetTimer(window_, kPause, kPauseLength, nullptr); }

 private:
  static LRESULT CALLBACK Hear(HWND window, UINT message, WPARAM first,
                               LPARAM second) {
    auto* self =
        reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == kTouched) {
      const std::unique_ptr<std::string> text(
          reinterpret_cast<std::string*>(second));
      if (self != nullptr) self->Act(*text);
      return 0;
    }
    if (self != nullptr && message == kChanged) {
      if (self->watcher_ && self->watcher_->Matters()) self->Soon();
      return 0;
    }
    if (self != nullptr && message == WM_TIMER) {
      KillTimer(window, first);
      if (first == kPause || self->IsTime()) {
        self->Look();
      } else {
        self->Wait();
      }
      return 0;
    }
    return DefWindowProcW(window, message, first, second);
  }

  bool IsTime() {
    TIME_ZONE_INFORMATION zone = {};
    const LONG kind = static_cast<LONG>(GetTimeZoneInformation(&zone));
    const auto now = std::pair(zone.Bias, kind);
    const bool moved = std::exchange(zone_, now) != now;
    return moved || (next_ && std::chrono::system_clock::now() >= *next_);
  }

  void Wait() const {
    using std::chrono::milliseconds;
    auto wait = kLongest;
    if (next_) {
      const auto left = std::chrono::ceil<milliseconds>(
          *next_ - std::chrono::system_clock::now());
      wait = std::clamp(left, milliseconds{100}, kLongest);
    }
    SetTimer(window_, kNext, static_cast<UINT>(wait.count()), nullptr);
  }

  void Look() {
    // The device may be in another zone by now.
    _tzset();
    const auto now = std::chrono::floor<std::chrono::minutes>(
        std::chrono::system_clock::now());
    next_.reset();
    try {
      if (LoadSettings(workspace_.Root()).reminders) {
        workspace_.InvalidateIndex();
        const auto check = reminders_.Check(now);
        for (const auto& tag : check.remove) Remove(tag);
        for (const auto& one : check.show) Show(one);
        next_ = check.next;
      } else {
        for (const auto& tag : reminders_.Stop()) Remove(tag);
      }
    } catch (const std::exception& error) {
      std::cerr << "reminders: " << error.what() << '\n';
      next_ = now + kRetry;
    }
    Wait();
  }

  void Show(const Reminder& one) const {
    std::string buttons;
    const auto add = [&](const char* action, const std::string& label) {
      buttons += "<action content=\"" + Escaped(label) + "\" arguments=\"" +
                 action + ' ' + one.tag + "\"/>";
    };
    if (one.count == 1) {
      add("done", Tr("Done"));
      add("later", Tr("In an hour"));
    } else {
      add("open", Tr("Open"));
    }
    // It stays until the user has seen it.
    const std::string text =
        "<toast scenario=\"reminder\" launch=\"open " + one.tag +
        "\"><visual><binding template=\"ToastGeneric\"><text>" +
        Escaped(one.title) + "</text><text>" + Escaped(one.body) +
        "</text></binding></visual><actions>" + buttons + "</actions></toast>";
    ComPtr<IInspectable> made;
    Must(RoActivateInstance(
        Name(RuntimeClass_Windows_Data_Xml_Dom_XmlDocument).Get(),
        made.GetAddressOf()));
    ComPtr<xml::IXmlDocumentIO> reader;
    Must(made.As(&reader));
    Must(reader->LoadXml(Name(Wide(text)).Get()));
    ComPtr<xml::IXmlDocument> document;
    Must(made.As(&document));
    ComPtr<toast::IToastNotification> notification;
    Must(Factory<toast::IToastNotificationFactory>(
             RuntimeClass_Windows_UI_Notifications_ToastNotification)
             ->CreateToastNotification(document.Get(),
                                       notification.GetAddressOf()));
    ComPtr<toast::IToastNotification2> named;
    Must(notification.As(&named));
    Must(named->put_Tag(Name(Wide(one.tag)).Get()));
    Must(named->put_Group(Name(group_).Get()));
    ComPtr<Heard> touch;
    touch.Attach(new Touch(ear_));
    EventRegistrationToken token = {};
    Must(notification->add_Activated(touch.Get(), &token));
    ComPtr<toast::IToastNotifier> notifier;
    Must(Factory<toast::IToastNotificationManagerStatics>(
             RuntimeClass_Windows_UI_Notifications_ToastNotificationManager)
             ->CreateToastNotifierWithId(Name(kApp).Get(),
                                         notifier.GetAddressOf()));
    Must(notifier->Show(notification.Get()));
  }

  // Also those that the app left before it was closed.
  void Remove(const std::string& tag) const {
    ComPtr<toast::IToastNotificationHistory> history;
    Must(Factory<toast::IToastNotificationManagerStatics2>(
             RuntimeClass_Windows_UI_Notifications_ToastNotificationManager)
             ->get_History(history.GetAddressOf()));
    // It may be gone already.
    history->RemoveGroupedTagWithId(Name(Wide(tag)).Get(), Name(group_).Get(),
                                    Name(kApp).Get());
  }

  // `text` is what to do and the tag.
  void Act(const std::string& text) {
    const auto blank = text.find(' ');
    if (blank == std::string::npos) return;
    const auto action = text.substr(0, blank);
    const auto tag = text.substr(blank + 1);
    try {
      if (action == "later") {
        reminders_.Later(tag, std::chrono::floor<std::chrono::minutes>(
                                  std::chrono::system_clock::now()));
        Remove(tag);
        return Look();
      }
      if (action == "done") {
        if (handlers_.save && !handlers_.save()) return;
        // If it is not as it was, the user has to look.
        if (!reminders_.Done(tag, Now().day)) return handlers_.open(tag, "");
        Remove(tag);
        if (handlers_.changed) handlers_.changed();
        return Look();
      }
      handlers_.open(tag, "");
    } catch (const std::exception& error) {
      std::cerr << "reminders: " << error.what() << '\n';
    }
  }

  Workspace& workspace_;
  Reminders reminders_;
  const Handlers handlers_;
  const std::wstring group_;
  HWND window_ = nullptr;
  Ear ear_;
  std::unique_ptr<Watcher> watcher_;
  std::optional<Instant> next_;
  std::pair<LONG, LONG> zone_;
};

Notifier::Notifier(Workspace& workspace, Role /*role*/, Handlers handlers)
    : impl_(std::make_unique<Impl>(workspace, std::move(handlers))) {}

Notifier::~Notifier() = default;

void Notifier::Check() {
  impl_->Soon();
}

}  // namespace mandua::remind
