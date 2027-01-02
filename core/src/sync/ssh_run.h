#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sync/ssh.h"

namespace mandua::sync {

/** @brief Gives ssh a password when it asks, without it being in any file,
 * argument or environment. Each system does it in its way. */
class Asked {
 public:
  Asked() = default;
  virtual ~Asked() = default;
  Asked(const Asked&) = delete;
  Asked& operator=(const Asked&) = delete;

  /** @brief Gets what ssh needs to ask.
   * @return Variables of its environment, as `NAME=value`. */
  [[nodiscard]] virtual std::vector<std::string> Environment() const = 0;
};

/** @brief Keeps a password until ssh asks for it.
 * @param password The password.
 * @return What gives it, while it exists. */
std::unique_ptr<Asked> Keep(const std::string& password);

/** @brief Tells whether this system has an ssh that can ask that way. */
bool HasSsh();

/** @brief Runs ssh until it ends.
 * @param words The program and its arguments.
 * @param added Variables for its environment.
 * @param input What it reads.
 * @param sent Told how many bytes it took; may be empty.
 * @param cancelled Ends it, once it is true.
 * @param answer Receives what it printed.
 * @return How it ended, or nothing if it was ended from here.
 */
std::optional<int> RunSsh(const std::vector<std::string>& words,
                          const std::vector<std::string>& added,
                          std::istream& input,
                          const std::function<void(std::uintmax_t)>& sent,
                          const std::atomic<bool>& cancelled,
                          Ssh::Answer& answer);

}  // namespace mandua::sync
