#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace mandua::sync {

/** @brief Tells whether there is a lasting place for secrets: a container has
 * to be given one. */
bool KeepsSecrets();
/** @brief Returns a random name for a file of secrets. */
std::string NewSecretName();
/**
 * @brief Writes secrets so that only the user can read them.
 * @param kind Folder of the state directory they go to.
 * @param name What NewSecretName() returned.
 * @param secrets What to keep.
 */
void WriteSecret(std::string_view kind, std::string_view name,
                 const nlohmann::json& secrets);
/** @brief Returns the object kept under @p name, if it is there. The name may
 * come from anybody. */
std::optional<nlohmann::json> ReadSecret(std::string_view kind,
                                         std::string_view name);
/** @brief Removes the file of @p name, if it is there. */
void RemoveSecret(std::string_view kind, std::string_view name);

}  // namespace mandua::sync
