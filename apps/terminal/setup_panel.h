#pragma once

#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/diagram.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/away.h"
#include "mandua/sync/computer_connection.h"
#include "mandua/sync/phone_connection.h"
#include "mandua/sync/server_setup.h"
#include "mandua/sync/setup.h"

#include "terminal/preview.h"

namespace mandua {

/** @brief Panel over the terminal app that connects a folder to a server, or
 * shows the code to connect another device. */
class SetupPanel : public ftxui::ComponentBase {
 public:
  /** @brief What the panel asks of the app; any may be empty. */
  struct Host {
    /** @brief Draws again; called on another thread. */
    std::function<void()> wake;
    /** @brief The folder was configured, so it can be synchronized. */
    std::function<void()> configured;
    /** @brief Puts text on the clipboard. */
    std::function<void(const std::string&)> copy;
    /** @brief Gets how the synchronization goes. */
    std::function<sync::AutoStatus()> status;
    /** @brief Saves the page with a recovery key and gets where it is. */
    std::function<std::filesystem::path(const std::string& key)> sheet;
    /** @brief Gets what sets up a computer that is always on, which goes on
     * without the panel. */
    std::function<std::shared_ptr<sync::ServerSetup>(sync::ServerPurpose)>
        server;
  };

  /** @brief What the panel is for. */
  enum class Purpose {
    /** @brief Choosing what to connect, with nothing connected yet. */
    kStart,
    /** @brief Choosing which of two computers has the notes. */
    kWhich,
    /** @brief Giving the code that another device shows. */
    kConnect,
    /** @brief Beginning again from this computer, which is asked first. */
    kAnew,
    /** @brief Connecting another computer that is beside this one. */
    kComputer,
    /** @brief Showing a code for one that is not in the same network. */
    kShare,
    /** @brief Connecting a phone that is beside this computer. */
    kPhone,
    /** @brief Choosing whether to synchronize away from home. */
    kAway,
    /** @brief Setting up a computer that is always on. */
    kServer,
    /** @brief Updating it. */
    kUpdate,
  };

  /** @brief Creates the panel.
   * @param root Notes directory.
   * @param purpose What it is for.
   * @param host Callbacks into the app.
   */
  SetupPanel(const std::filesystem::path& root, Purpose purpose, Host host);

  /** @brief Tells whether the user is done with it.
   * @return True once it can be removed.
   */
  [[nodiscard]] bool Closed() const { return closed_; }

  /** @brief Tells whether it can be removed without losing anything.
   * @return False while a vault is created or its recovery key is not saved.
   */
  [[nodiscard]] bool MayLeave() const;

  /** @brief Puts pasted text in the focused field.
   * @param text Text; only its first line is used.
   */
  void Paste(std::string text);

  /** @brief Draws the panel.
   * @param columns Width of the screen.
   * @param rows Height of the screen.
   * @return Element to lay over the rest.
   */
  ftxui::Element Draw(int columns, int rows);

  /** @brief Reacts to a click.
   * @param mouse Mouse event.
   */
  void Point(const ftxui::Mouse& mouse);

  /** @brief Reacts to a key.
   * @param event Key pressed.
   * @return True, as nothing behind the panel gets keys.
   */
  bool OnEvent(ftxui::Event event) override;

  /** @brief Gets the field being typed in.
   * @return Field, or `nullptr` while a button is selected.
   */
  ftxui::Component ActiveChild() override;

  /** @brief Tells that it can be focused.
   * @return True.
   */
  bool Focusable() const override { return true; }

 private:
  // Something to fill in or press.
  struct Control {
    enum class Kind { kField, kToggle, kButton };
    Kind kind = Kind::kButton;
    std::string label;
    ftxui::Component input;
    std::string* text = nullptr;
    bool* value = nullptr;
    std::function<void()> press;
  };

  ftxui::Component Input(std::string* text, bool hidden);
  std::vector<Control> Controls(const sync::SetupState& state);
  void Refresh();
  void Move(int step);
  void Enter();
  void Submit();
  void Leave();
  void Copy(const std::string& text);
  void SaveSheet();
  void Invite();
  void Become(Purpose purpose);
  void BeginPhone(bool anew);
  std::vector<Control> Choices();
  void Choose(bool relay);
  [[nodiscard]] bool Busy() const;
  std::vector<Control> AwayControls();
  std::vector<Control> PhoneControls(const sync::PhoneState& state);
  std::vector<Control> RecoveryControls(const std::string& key);
  std::vector<Control> JoinControls(const sync::ComputerState& state);
  void Join();
  void RefreshJoin();
  void SubmitPhone();
  void EnterNumber();
  void RefreshPhone();
  std::vector<Control> ServerControls(const sync::ServerSetupState& state);
  void SubmitServer();
  void RefreshServer();
  ftxui::Element DrawPhone(const sync::PhoneState& state, int width, int rows);
  ftxui::Element DrawPage(int columns, int rows);

  const std::filesystem::path root_;
  Purpose purpose_;
  const Host host_;
  // Only to share.
  std::unique_ptr<sync::Invitation> invitation_;
  // Only to change what is done away from home.
  std::unique_ptr<sync::AwayChoice> away_;
  bool chosen_ = false;
  // Whether the address of a relay is being typed.
  bool owning_ = false;
  // Whether the page on how that works is shown, and from which line.
  bool explaining_ = false;
  int scroll_ = 0;
  Diagrams diagrams_;
  PreviewTargets targets_;
  // What was typed; first, as the fields refer to it.
  std::string code_;
  std::string secret_;
  std::string passphrase_;
  std::string relay_;
  std::string number_;
  // The one that was given last.
  std::string tried_;
  std::string server_host_;
  std::string server_user_;
  std::string server_password_;
  bool saved_ = false;
  bool shown_ = false;
  bool told_ = false;
  bool closed_ = false;
  std::string message_;
  int cursor_ = 0;
  ftxui::Component code_input_;
  ftxui::Component secret_input_;
  ftxui::Component passphrase_input_;
  ftxui::Component relay_input_;
  ftxui::Component number_input_;
  ftxui::Component server_host_input_;
  ftxui::Component server_user_input_;
  ftxui::Component server_password_input_;
  ftxui::Component empty_;
  sync::SetupStep step_ = sync::SetupStep::kServer;
  sync::PhoneStep phone_step_ = sync::PhoneStep::kCreate;
  std::vector<Control> controls_;
  std::size_t at_ = 0;
  // Where the controls were last drawn.
  std::deque<ftxui::Box> boxes_;
  // Last, so that it stops before what it tells goes away.
  sync::Setup setup_;
  // Only to connect a phone.
  std::unique_ptr<sync::PhoneConnection> phone_;
  // Shares the notes while the code for another computer is shown.
  std::unique_ptr<sync::PhoneConnection> sharing_;
  // Only to connect to the computer that showed a short code.
  std::unique_ptr<sync::ComputerConnection> join_;
  sync::ComputerStep join_step_ = sync::ComputerStep::kCode;
  // Only to set up a computer that is always on.
  std::shared_ptr<sync::ServerSetup> server_;
  sync::ServerStep server_step_ = sync::ServerStep::kCreate;
};

}  // namespace mandua
