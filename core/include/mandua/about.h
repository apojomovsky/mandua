#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief What this program was built from. */
struct BuildInfo {
  /** @brief Version of the application. */
  std::string version;
  /** @brief Abbreviated commit and its date, or `unknown`. */
  std::string commit;
  /** @brief CMake build type. */
  std::string type;
  /** @brief Compiler and its version. */
  std::string compiler;
};

/** @brief Says which build this is, to compare it with that of another device.
 * @return Version and time of its commit, as in `0.2.0 1798761600`.
 */
[[nodiscard]] std::string BuildStamp();

/** @brief Compares two builds.
 * @param there What BuildStamp() said in another device.
 * @param here The same of this one.
 * @return Whether that one is earlier; false if either cannot be read.
 */
[[nodiscard]] bool IsOlderBuild(std::string_view there, std::string_view here);

/** @brief Who makes Mandu'a. */
inline constexpr const char* kAuthor = "Alexis Pojomovsky";

/** @brief Where the project is, which MadeInParaguay() links to. */
inline constexpr const char* kProjectAddress =
    "https://github.com/apojomovsky/mandua";

/** @brief The heart of MadeInParaguay(), which the apps draw in kHeartColour.
 */
inline constexpr const char* kHeart = "\u2665";

/** @brief Red of the heart, as `0xRRGGBB`: it is seen on light and on dark. */
inline constexpr int kHeartColour = 0xE5484D;

/** @brief Says where it is made, and how.
 * @return One line with a kHeart in it, in the language of the app.
 */
[[nodiscard]] std::string MadeInParaguay();

/** @brief A third-party library. */
struct Library {
  /** @brief Name of the package. */
  std::string name;
  /** @brief Version of the package. */
  std::string version;
};

/** @brief Describes this build.
 * @return Version, commit, build type and compiler.
 */
[[nodiscard]] BuildInfo AboutBuild();

/** @brief Lists the libraries compiled into the applications.
 *
 * Libraries provided by the system, such as wxWidgets on Linux, are not known
 * here.
 * @return Libraries sorted by name.
 */
[[nodiscard]] std::vector<Library> BundledLibraries();

}  // namespace mandua
