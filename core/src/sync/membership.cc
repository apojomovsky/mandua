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
                           const Membership& member) {
  const auto body = Json{{"vault", vault_id},
                         {"key", Hex(member.public_key)},
                         {"receiving", Hex(member.receiving)},
                         {"credential", Hex(member.credential)}}
                        .dump();
  return Hex(Sign(joining, Signed(body))) + '\n' + body;
}

std::string MakeMembership(const Self& joining, std::string_view vault_id,
                           const Self& member, std::string_view credential) {
  return MakeMembership(
      joining, vault_id,
      Membership{member.id, member.public_key, ReceiverOf(member).public_key,
                 Hash(credential, {})});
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
    std::string receiving;
    if (json.contains("receiving")) {
      receiving = Unhex(json["receiving"].get<std::string>());
      if (!IsReceiving(receiving)) return std::nullopt;
    }
    return Membership{IdOf(public_key), public_key, receiving,
                      Unhex(json.at("credential").get<std::string>())};
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

}  // namespace mandua::sync
