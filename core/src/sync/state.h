#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/sync/sync.h"

#include "sqlite.h"
#include "sync/versions.h"

namespace mandua::sync {

/** @brief Setting that is "1" since this device was removed, until it is
 * connected again. */
inline constexpr const char* kRemovedSetting = "removed";
/** @brief Setting with the file of the key of this device. */
inline constexpr const char* kDeviceSetting = "device";
/** @brief Folder of secrets with the keys of devices. */
inline constexpr const char* kDeviceKeys = "devices";
/** @brief "1" while the server does not know this device, or is another. */
inline constexpr const char* kForgottenSetting = "forgotten";

/** @brief What was last synchronized for one path. */
struct Entry {
  /** @brief Server revision it corresponds to. */
  std::int64_t revision = 0;
  /** @brief Whether that version was a deletion. */
  bool deleted = false;
  /** @brief Hash of its content. */
  std::string hash;
  /** @brief Its content, kept for Markdown only, as the base of a merge. */
  std::string content;
  /** @brief Changes that it includes. */
  Versions versions;
};

/** @brief What tells that a file needs no work, without reading it. */
struct Mark {
  /** @brief Server revision it corresponds to. */
  std::int64_t revision = 0;
  /** @brief Its size and times when it was that version; may be empty. */
  std::string stamp;
};

/** @brief An object that this device cannot have, so as not to bring it in each
 * run. */
struct LeftOut {
  /** @brief Its revision; another one is looked at. */
  std::int64_t revision = 0;
  /** @brief What decided; with another, it is looked at again. */
  std::string with;
  /** @brief Hash of its bytes, if they were damaged. */
  std::string damaged;
  /** @brief Why, for people. */
  std::string reason;
};

/** @brief The record of a folder, `.mandua/sync.sqlite`. */
class State {
 public:
  /** @brief Opens or creates the database of @p root. */
  explicit State(const std::filesystem::path& root);

  /** @brief Returns every path ever synchronized. */
  std::vector<std::string> Paths() const;
  /** @brief Returns the marks of every path ever synchronized. */
  std::map<std::string, Mark> Marks() const;
  /** @brief Remembers that @p path had @p stamp as last synchronized. */
  void SetStamp(std::string_view path, std::string_view stamp);
  /** @brief Returns what was last synchronized for @p path, if anything. */
  std::optional<Entry> Find(std::string_view path) const;
  /**
   * @brief Remembers a synchronized version.
   * @param path Relative file name.
   * @param revision Server revision.
   * @param content File content, or empty for a deletion.
   * @param versions Changes that it includes.
   */
  void Record(std::string_view path, std::int64_t revision,
              const std::optional<std::string>& content,
              const Versions& versions);

  /** @brief Returns the objects of the server that were left out. */
  std::map<std::string, LeftOut> AllLeftOut() const;
  /** @brief Remembers that the object @p id was left out. */
  void LeaveOut(std::string_view id, const LeftOut& left);
  /** @brief Forgets that the object @p id was left out, if it was. */
  void TakeIn(std::string_view id);

  /** @brief Returns the stored setting @p name, if any. */
  std::optional<std::string> Setting(std::string_view name) const;
  /** @brief Stores @p value as the setting @p name. */
  void Set(std::string_view name, std::string_view value);
  /** @brief Removes the setting @p name, if it is there. */
  void Drop(std::string_view name);
  /**
   * @brief Makes the folder use a connection, and drops what secrets earlier
   * versions left here, all or nothing.
   * @param config The connection.
   * @param name File of its secrets, already written.
   * @param moving Whether to give way to a connection the folder already has.
   * @return The file that is of no use now, if any.
   */
  std::optional<std::string> Connect(const DeviceConfig& config,
                                     const std::string& name, bool moving);
  /** @brief Overwrites the space of dropped secrets, if still pending. */
  void ClearTraces();
  /**
   * @brief Drops all that the folder knows of its connection, all or nothing.
   * @return The files of secrets that are of no use now: of the connection and
   * of the device. Either may be empty.
   */
  std::pair<std::string, std::string> Disconnect();
  /** @brief Drops all file records, as when the vault changes. */
  void ForgetFiles();

 private:
  /** @brief The open database. */
  sql::Database database_;
};

/** @brief Makes a folder one that was never connected, with its notes as they
 * are. Nobody else is told, and nothing may be synchronizing. */
void ForgetConnection(const std::filesystem::path& root);

}  // namespace mandua::sync
