#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "mandua/language.h"
#include "mandua/places.h"
#include "mandua/sync/remote.h"
#include "mandua/sync/vault.h"

namespace mandua::sync {

struct DeviceConfig;

/** @brief A folder of notes, on some computer or phone, that shares a vault. */
struct Device {
  /** @brief Identifier, made from its public key. */
  std::string id;
  /** @brief Name to show, never empty. */
  std::string name;
  /** @brief System that it says it runs, such as "Android"; never empty. */
  std::string system;
  /** @brief What it says it looks like. */
  DeviceForm form = DeviceForm::kComputer;
  /** @brief When it was connected, by its own clock. */
  std::chrono::system_clock::time_point joined;
  /** @brief When it last synchronized, give or take an hour. */
  std::chrono::system_clock::time_point seen;
  /** @brief Whether it is the one asking. */
  bool ours = false;
};

/** @brief Tells the others that this device is there, now and then.
 *
 * Makes its identity the first time. Does nothing if it was told lately, or if
 * there is no lasting place for the key.
 * @param root Notes directory, being synchronized.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @throws std::runtime_error if the server or the disk fails.
 */
void CheckIn(const std::filesystem::path& root, Remote& remote,
             const VaultKey& key);

/** @brief Takes the changes of key that other devices made.
 *
 * Gives the server back those that it lost, as when it was restored from a
 * backup.
 * @param root Notes directory; its connection is updated if it has one.
 * @param remote Server to use.
 * @param key Unlocked vault, which gets the new keys.
 * @return Whether there was any.
 * @throws std::runtime_error if the server fails, or returned a change that no
 * device of the vault made for this one.
 */
bool CatchUp(const std::filesystem::path& root, Remote& remote, VaultKey& key);

/** @brief Keeps how the server is found from other networks, as it says now,
 * and its address in this one if it changed.
 * @param root Notes directory; its connection is updated if that changed.
 * @param remote Server to use.
 * @throws std::runtime_error if the server cannot be used.
 */
void LearnTheWay(const std::filesystem::path& root, Remote& remote);

/** @brief Shuts a device out: the server refuses it, and what comes after is
 * encrypted with a key that it does not get. Nothing is erased from it.
 * @param root Notes directory; its connection is updated if it has one.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @param id Device to remove.
 * @return The vault with its new key.
 * @throws std::invalid_argument if it is this device.
 * @throws std::runtime_error if this device was never told to the server, or
 * the server fails.
 */
VaultKey RemoveDevice(const std::filesystem::path& root, Remote& remote,
                      VaultKey key, std::string_view id);

/** @brief Tells the others that this device leaves, and makes the folder one
 * that was never connected. The next of the others that looks removes it. Its
 * notes stay here, and were synchronized first.
 * @param root Notes directory, connected to a server.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @throws std::runtime_error if the server or the disk fails; it is connected
 * as before then.
 */
void LeaveDevices(const std::filesystem::path& root, Remote& remote,
                  const VaultKey& key);

/** @brief Removes the devices that said that they left.
 * @param root Notes directory.
 * @param remote Server to use.
 * @param key Unlocked vault, which gets the new keys.
 * @throws std::runtime_error if the server fails.
 */
void RemoveWhoLeft(const std::filesystem::path& root, Remote& remote,
                   VaultKey& key);

/** @brief Gets the devices that share the vault.
 * @param root Notes directory.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @return This device and then the others, the last seen first; an empty
 * optional if the server is of a version that does not know them.
 * @throws std::runtime_error if the server fails or served altered content.
 */
[[nodiscard]] std::optional<std::vector<Device>> ListDevices(
    const std::filesystem::path& root, Remote& remote, const VaultKey& key);

/** @brief Names a device, for all of them.
 * @param root Notes directory.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @param id Device to name.
 * @param name New name.
 * @throws std::invalid_argument if the name is empty.
 * @throws std::runtime_error if this device was never told to the server, the
 * other is not known, or the server fails.
 */
void RenameDevice(const std::filesystem::path& root, Remote& remote,
                  const VaultKey& key, std::string_view id,
                  std::string_view name);

/** @brief Gets what to say about when a device was seen.
 * @param device Device.
 * @param now Current time.
 * @return Text for the user.
 */
[[nodiscard]] std::string SeenLabel(const Device& device,
                                    std::chrono::system_clock::time_point now);

/** @brief Gets what to say about a device, below its name.
 * @param device Device.
 * @param now Current time.
 * @return Its system and when it was seen, for the user.
 */
[[nodiscard]] std::string DeviceLabel(
    const Device& device, std::chrono::system_clock::time_point now);

/** @brief What the list of devices is for; translated by Tr(). */
inline constexpr const char* kDevicesHelp =
    Mark("These devices share your notes. Each has a complete copy.");

/** @brief What a list of devices shows. */
struct DeviceListState {
  /** @brief Whether the server is being asked. */
  bool busy = false;
  /** @brief Whether the list came from the server since it was opened, and not
   * from an earlier time. Only then can devices be named. */
  bool current = false;
  /** @brief When the server gave the list; nothing if it never did. */
  std::optional<std::chrono::system_clock::time_point> known;
  /** @brief Devices, as last known. At least this one. */
  std::vector<Device> devices;
  /** @brief Whether the last request got no answer. */
  bool unreachable = false;
  /** @brief Why it failed otherwise, for the user; empty if it did not. */
  std::string error;
  /** @brief Whether this device left, so there is nothing more to show. */
  bool left = false;
  /** @brief Whether it was asked to leave, and the others could not be told. */
  bool cannot_leave = false;
  /** @brief Whether the always-on device is one that an app set up, with an
   * earlier version than this one. */
  bool outdated = false;
  /** @brief Name or address of the device that shares the notes, as it was last
   * found; empty if it is this computer. */
  std::string shared_by;
};

/** @brief What is said of an always-on device to update; translated by Tr(). */
inline constexpr const char* kUpdateNotice =
    Mark("There is an update for your always-on device");

/** @brief Gets what to say below a list of devices.
 * @param state What it shows.
 * @param now Current time.
 * @return Text for the user.
 */
[[nodiscard]] std::string DeviceListNote(
    const DeviceListState& state, std::chrono::system_clock::time_point now);

/** @brief The devices of a folder, for an interface that must not wait.
 *
 * The server is contacted on another thread. What is asked for while busy is
 * ignored.
 */
class DeviceList {
 public:
  /** @brief Starts with the last known devices, and asks for them.
   * @param root Notes directory.
   * @param changed Told, on another thread, that there is an answer; may be
   * empty.
   */
  explicit DeviceList(std::filesystem::path root,
                      std::function<void()> changed = {});

  /** @brief Abandons what is running. */
  ~DeviceList();

  DeviceList(const DeviceList&) = delete;
  DeviceList& operator=(const DeviceList&) = delete;

  /** @brief Gets what to show.
   * @return Copy of the state.
   */
  [[nodiscard]] DeviceListState State() const;

  /** @brief Asks again. */
  void Refresh();

  /** @brief Names a device and asks again.
   * @param id Device to name.
   * @param name New name.
   */
  void Rename(std::string id, std::string name);

  /** @brief Removes a device and asks again.
   * @param id Device to remove.
   */
  void Remove(std::string id);

  /** @brief Disconnects this device. The state tells how it went.
   * @param anyway Whether to do it without telling the others.
   */
  void Leave(bool anyway);

 private:
  // Does something with the server, and asks for the devices.
  void Run(std::function<void(Remote&, VaultKey&)> work);
  // Changes the state on another thread, and tells it.
  void Start(std::function<void(DeviceListState&)> work);
  [[nodiscard]] DeviceConfig Connected() const;
  // Destroying this cancels it from then on.
  std::shared_ptr<Remote> Reach(const DeviceConfig& config);

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  mutable std::mutex mutex_;
  DeviceListState state_;
  // Shared with the thread that uses it; under the mutex.
  std::shared_ptr<Remote> remote_;
  bool leaving_ = false;
  std::thread worker_;
};

/** @brief Asks whether to remove a device, for people; say kRemovalHelp too.
 * @param device The device.
 * @return Question.
 */
[[nodiscard]] std::string RemovalQuestion(const Device& device);

/** @brief What removing a device does and does not. */
inline constexpr const char* kRemovalHelp = Mark(
    "It stops receiving your notes. Those already on it stay there, and "
    "whoever gets past its screen lock can read them. You can connect it again "
    "whenever you want.");

/** @brief Asks whether to disconnect this device; say DepartureHelp too. */
inline constexpr const char* kDepartureQuestion =
    Mark("Disconnect this device?");

/** @brief What is asked if the others cannot be told. */
inline constexpr const char* kLeaveAnywayQuestion =
    Mark("Your other devices could not be told. Disconnect anyway?");

/** @brief What happens then. */
inline constexpr const char* kLeaveAnywayHelp =
    Mark("They go on showing this one in Devices until you remove it there.");

/** @brief What is said once it is done. */
inline constexpr const char* kDeparted =
    Mark("This device is disconnected. Its notes are still here.");

/** @brief Tells what disconnecting this device does and does not.
 * @param root Notes directory.
 * @return Text for the user.
 */
[[nodiscard]] std::string DepartureHelp(const std::filesystem::path& root);

}  // namespace mandua::sync
