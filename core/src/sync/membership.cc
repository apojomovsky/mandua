#include "sync/membership.h"

#include <exception>

#include <nlohmann/json.hpp>

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;

// What is signed, so that a signature is of no use elsewhere.
std::string Signed(std::string_view body) {
  return "mandua membership 1\n" + std::string(body);
}

}  // namespace

Self JoiningKey(std::string_view lock_secret) {
  return FromSeed(Hash("mandua joining 1", lock_secret));
}

std::string MakeMembership(const Self& joining, std::string_view vault_id,
                           const std::string& public_key,
                           std::string_view credential) {
  const auto body = Json{{"vault", vault_id},
                         {"key", Hex(public_key)},
                         {"credential", Hex(Hash(credential, {}))}}
                        .dump();
  return Hex(Sign(joining, Signed(body))) + '\n' + body;
}

std::optional<Membership> ReadMembership(std::string_view joining,
                                         std::string_view vault_id,
                                         std::string_view text) {
  const auto end = text.find('\n');
  if (end == std::string_view::npos) return std::nullopt;
  const auto body = text.substr(end + 1);
  try {
    if (!IsSigned(joining, Signed(body),
                  Unhex(std::string(text.substr(0, end))))) {
      return std::nullopt;
    }
    const auto json = Json::parse(body);
    if (json.at("vault").get<std::string>() != vault_id) return std::nullopt;
    const auto public_key = Unhex(json.at("key").get<std::string>());
    return Membership{IdOf(public_key), public_key,
                      Unhex(json.at("credential").get<std::string>())};
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

}  // namespace mandua::sync
