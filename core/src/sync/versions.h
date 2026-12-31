#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace mandua::sync {

/** @brief Which changes a version of a file includes: for each device, its last
 * one. The server has no say in what is newer. */
class Versions {
 public:
  /** @brief Reads what `Text` wrote.
   * @param text Text.
   * @return Changes.
   * @throws std::runtime_error if it is anything else.
   */
  static Versions Read(std::string_view text);

  /** @brief Gets those of a version sent before they were counted, so that the
   * same content has the same ones everywhere.
   * @param hash Hash of its content; empty for a deletion.
   * @return Changes.
   */
  static Versions Uncounted(std::string_view hash);

  /** @brief Tells whether nothing of the other is missing here.
   * @param other The other version.
   * @return Whether this is the same or newer.
   */
  bool Include(const Versions& other) const;

  /** @brief Adds the changes of another version.
   * @param other The other version.
   * @return Changes of both.
   */
  Versions With(const Versions& other) const;

  /** @brief Adds a change.
   * @param device Identifier of who makes it.
   * @return Changes with that one, which nobody gave before.
   */
  Versions Changed(const std::string& device) const;

  /** @brief Tells who made what another version does not include.
   * @param before The other version.
   * @return Identifier of the device; empty if there are several or none.
   */
  std::string Since(const Versions& before) const;

  /** @brief Writes them down.
   * @return Text.
   */
  std::string Text() const;

  /** @brief Compares two versions.
   * @return Whether both include the same.
   */
  bool operator==(const Versions&) const = default;

 private:
  std::int64_t Last(const std::string& name) const;

  /** @brief The last change of each device. */
  std::map<std::string, std::int64_t> last_;
};

}  // namespace mandua::sync
