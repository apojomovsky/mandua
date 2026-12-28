#pragma once

#include <filesystem>
#include <string>

namespace mandua {

/** @brief What a device looks like, for who has to tell one from another. */
enum class DeviceForm {
  /** @brief A computer. */
  kComputer,
  /** @brief A phone. */
  kPhone,
  /** @brief A tablet. */
  kTablet,
};

/** @brief Where a program keeps what is not a note, as it runs in different
 * systems and in containers. */
struct Places {
  /** @brief Folder of the program for what it remembers about this device. */
  std::filesystem::path config;
  /** @brief Folder of the program for what this device must not share. */
  std::filesystem::path state;
  /** @brief Folder of the user, which has the notes unless told otherwise. */
  std::filesystem::path home;
  /** @brief Where the user finds the notes, if the program sees them somewhere
   * else, as in a container; may be empty. */
  std::filesystem::path shown_notes = {};
  /** @brief The same for `home`. */
  std::filesystem::path shown_home = {};
  /** @brief Whether `state` is still there the next time. */
  bool keeps_state = true;
  /** @brief Name of this computer or phone, for the other devices of the user;
   * may be empty. */
  std::string device_name = {};
  /** @brief System that it runs, such as "Linux", as its makers write it. */
  std::string device_system = {};
  /** @brief What it looks like. */
  DeviceForm device_form = DeviceForm::kComputer;
};

/** @brief Tells the core where to keep things. Every program does so before
 * anything else, as the core does not guess.
 * @param places Folders, which may not exist yet.
 */
void SetPlaces(Places places);

/** @brief Gets where to keep things.
 * @return What SetPlaces() was given.
 * @throws std::logic_error if it was not called.
 */
[[nodiscard]] const Places& CurrentPlaces();

/** @brief Finds the places of programs run by a user of a computer.
 *
 * Follows the XDG folders. `MANDUA_HOST_NOTES` and `MANDUA_HOST_HOME` tell a
 * program in a container where its folders are outside.
 * @return Places according to the environment.
 */
[[nodiscard]] Places PlacesOfUser();

}  // namespace mandua
