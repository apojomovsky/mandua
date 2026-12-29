// A change of the key of the contents, as four lines: two proofs and a
// signature in hexadecimal, and what it says in JSON. The server reads the last
// one, and cannot make the proofs. The second one needs the key before, which a
// removed device does not have, so nobody has to know who signs.
#include "sync/changes.h"

#include <sodium.h>

#include <algorithm>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "mandua/language.h"

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;

constexpr std::size_t kKeyBytes = crypto_aead_xchacha20poly1305_ietf_KEYBYTES;

struct Parts {
  std::string proof;
  std::string current;
  std::string signature;
  std::string body;
};

[[noreturn]] void Refuse() {
  throw std::runtime_error(
      Tr("Your always-on device returned a key that none of your devices "
         "made"));
}

std::optional<Parts> Split(std::string_view change) {
  std::string lines[3];
  try {
    for (auto& line : lines) {
      const auto end = change.find('\n');
      if (end == std::string_view::npos) return std::nullopt;
      line = Unhex(std::string(change.substr(0, end)));
      change.remove_prefix(end + 1);
    }
  } catch (const std::runtime_error&) {
    return std::nullopt;
  }
  return Parts{lines[0], lines[1], lines[2], std::string(change)};
}

// What is signed, so that a signature is of no use elsewhere.
std::string Signed(const std::string& body) {
  return "mandua change 1\n" + body;
}

bool IsProved(const std::string& proof, const Parts& parts,
              const std::string& key) {
  const auto expected = Hash(parts.signature + parts.body, key);
  return proof.size() == expected.size() &&
         sodium_memcmp(proof.data(), expected.data(), expected.size()) == 0;
}

std::string SealTo(std::string_view public_key, const std::string& secret) {
  std::string sealed(secret.size() + crypto_box_SEALBYTES, '\0');
  if (public_key.size() != crypto_box_PUBLICKEYBYTES ||
      crypto_box_seal(Bytes(sealed), Bytes(secret), secret.size(),
                      Bytes(public_key)) != 0) {
    throw std::runtime_error(Tr("Invalid key"));
  }
  return sealed;
}

std::optional<std::string> OpenWith(std::string_view secret_key,
                                    std::string_view sealed) {
  std::string public_key(crypto_box_PUBLICKEYBYTES, '\0');
  std::string secret(kKeyBytes, '\0');
  if (secret_key.size() != crypto_box_SECRETKEYBYTES ||
      sealed.size() != kKeyBytes + crypto_box_SEALBYTES ||
      crypto_scalarmult_base(Bytes(public_key), Bytes(secret_key)) != 0 ||
      crypto_box_seal_open(Bytes(secret), Bytes(sealed), sealed.size(),
                           Bytes(public_key), Bytes(secret_key)) != 0) {
    return std::nullopt;
  }
  return secret;
}

// The half of a device that receives, made from the one that signs.
std::string ReceivingKey(const std::string& public_key) {
  std::string receiving(crypto_box_PUBLICKEYBYTES, '\0');
  if (public_key.size() != crypto_sign_PUBLICKEYBYTES ||
      crypto_sign_ed25519_pk_to_curve25519(Bytes(receiving),
                                           Bytes(public_key)) != 0) {
    throw std::runtime_error(Tr("Invalid key"));
  }
  return receiving;
}

struct Checked {
  Parts parts;
  Json body;
};

Checked Check(const VaultKey& key, std::string_view change) {
  auto parts = Split(change);
  if (!parts || !IsProved(parts->proof, *parts, ProofKey(key)) ||
      !IsProved(parts->current, *parts, CurrentProofKey(key))) {
    Refuse();
  }
  auto body = Json::parse(parts->body, nullptr, false);
  try {
    if (body.at("vault").get<std::string>() != key.vault_id ||
        body.at("number").get<std::uint32_t>() != KeyNumber(key) + 1 ||
        body.at("before").get<std::string>() !=
            Hex(ChangeHash(LastChange(key)))) {
      Refuse();
    }
    // Whoever removes stays, and its identifier comes from its public key.
    const auto by = body.at("by").get<std::string>();
    const auto signer = Unhex(body.at("stay").at(by).get<std::string>());
    if (by != IdOf(signer) ||
        !IsSigned(signer, Signed(parts->body), parts->signature)) {
      Refuse();
    }
  } catch (const Json::exception&) {
    Refuse();
  }
  return {*std::move(parts), std::move(body)};
}

VaultKey With(const VaultKey& key, std::string_view change,
              std::string content) {
  auto next = key;
  next.later.push_back(std::move(content));
  next.changes.emplace_back(change);
  return next;
}

std::string SealedFor(const Json& body, const std::string& whom) {
  const auto& sealed = body.at("keys");
  return sealed.contains(whom) ? Unhex(sealed.at(whom).get<std::string>())
                               : std::string();
}

}  // namespace

std::optional<ChangeFacts> ReadChange(std::string_view change) {
  const auto parts = Split(change);
  if (!parts) return std::nullopt;
  const auto body = Json::parse(parts->body, nullptr, false);
  try {
    return ChangeFacts{body.at("number").get<std::uint32_t>(),
                       body.at("removed").get<std::string>(),
                       body.at("by").get<std::string>()};
  } catch (const Json::exception&) {
    return std::nullopt;
  }
}

std::vector<Member> Members(const VaultKey& key) {
  std::vector<Member> members;
  const auto parts = Split(LastChange(key));
  if (!parts) return members;
  // It was checked when it was taken.
  const auto body = Json::parse(parts->body);
  for (const auto& [id, public_key] : body.at("stay").items()) {
    members.push_back({id, Unhex(public_key.get<std::string>())});
  }
  return members;
}

std::string MakeChange(const VaultKey& key, const Self& self,
                       const std::vector<Member>& staying,
                       std::string_view removed) {
  const auto content = RandomBytes(kKeyBytes);
  Json keys = {{"lock", Hex(SealTo(key.lock, content))}};
  Json stay = Json::object();
  for (const auto& member : staying) {
    stay[member.id] = Hex(member.public_key);
    keys[member.id] = Hex(SealTo(ReceivingKey(member.public_key), content));
  }
  const auto body = Json{
      {"vault", key.vault_id},
      {"number", KeyNumber(key) + 1},
      {"before", Hex(ChangeHash(LastChange(key)))},
      {"removed", removed},
      {"by", self.id},
      {"stay", stay},
      {"keys", keys}}.dump();
  const auto signature = Sign(self, Signed(body));
  return Hex(Hash(signature + body, ProofKey(key))) + '\n' +
         Hex(Hash(signature + body, CurrentProofKey(key))) + '\n' +
         Hex(signature) + '\n' + body;
}

VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    const Self& self) {
  const auto [parts, body] = Check(key, change);
  try {
    std::string receiving(crypto_box_SECRETKEYBYTES, '\0');
    crypto_sign_ed25519_sk_to_curve25519(Bytes(receiving),
                                         Bytes(self.secret_key));
    auto content = OpenWith(receiving, SealedFor(body, self.id));
    if (!content) {
      throw std::runtime_error(
          Tr("This device has no key for what is new. Connect it again"));
    }
    return With(key, change, *std::move(content));
  } catch (const Json::exception&) {
    Refuse();
  }
}

VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    std::string_view lock_secret) {
  const auto [parts, body] = Check(key, change);
  try {
    auto content = OpenWith(lock_secret, SealedFor(body, "lock"));
    if (!content) Refuse();
    return With(key, change, *std::move(content));
  } catch (const Json::exception&) {
    Refuse();
  }
}

bool TellsRemoval(const VaultKey& key, std::string_view change,
                  std::string_view id) {
  const auto parts = Split(change);
  const auto facts = ReadChange(change);
  return parts && facts && facts->removed == id &&
         IsProved(parts->proof, *parts, ProofKey(key));
}

}  // namespace mandua::sync
