// A change of the key of the contents, as two lines: a signature in
// hexadecimal, and what it says in JSON. Whoever signs shows the membership
// that the passphrase gave it, so the server can check it too.
//
// Version 0.1.1 sealed the key with X25519 alone, and signed it as form 2.
// Those are taken only when the passphrase is given, as what came before.
// Version 0.1.0 wrote four lines: two proofs, a signature and JSON, and the
// same holds for them.
#include "sync/changes.h"

#include <sodium.h>

#include <algorithm>
#include <set>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "mandua/language.h"

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

using Json = nlohmann::json;

constexpr std::size_t kKeyBytes = crypto_aead_xchacha20poly1305_ietf_KEYBYTES;

// Of the earlier form.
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
std::string Signed(std::string_view body, int form) {
  return "mandua change " + std::to_string(form) + "\n" + std::string(body);
}

bool IsProved(const std::string& proof, const Parts& parts,
              const std::string& key) {
  const auto expected = Hash(parts.signature + parts.body, key);
  return proof.size() == expected.size() &&
         sodium_memcmp(proof.data(), expected.data(), expected.size()) == 0;
}

// The key that a change of the earlier form seals to the lock; empty if any of
// it is wrong.
std::string OpenEarlier(const VaultKey& key, const Parts& parts,
                        std::string_view lock_secret) {
  if (!IsProved(parts.proof, parts, ProofKey(key)) ||
      !IsProved(parts.current, parts, CurrentProofKey(key))) {
    return {};
  }
  try {
    const auto body = Json::parse(parts.body);
    const auto by = body.at("by").get<std::string>();
    const auto signer = Unhex(body.at("stay").at(by).get<std::string>());
    if (body.at("vault").get<std::string>() != key.vault_id ||
        body.at("number").get<std::uint32_t>() != KeyNumber(key) + 1 ||
        body.at("before").get<std::string>() !=
            Hex(ChangeHash(LastChange(key))) ||
        by != IdOf(signer) ||
        !IsSigned(signer, Signed(parts.body, 1), parts.signature)) {
      return {};
    }
    return EarlierOpenWith(lock_secret,
                           Unhex(body.at("keys").at("lock").get<std::string>()))
        .value_or("");
  } catch (const std::exception&) {
    return {};
  }
}

std::string_view BodyOf(std::string_view change) {
  return change.substr(change.find('\n') + 1);
}

std::string Commitment(std::string_view content) {
  return Hash("mandua commitment", content);
}

std::string PastOf(std::uint32_t number) {
  return "mandua past " + std::to_string(number);
}

// Fills the keys that could not be opened when they came.
void Recall(VaultKey& key, std::string_view past) {
  const auto known = Disclose(key.later.back(), PastOf(KeyNumber(key)), past);
  if (!known || known->size() != (key.later.size() - 1) * kKeyBytes) return;
  for (std::size_t i = 0; i + 1 < key.later.size(); ++i) {
    const auto content = known->substr(i * kKeyBytes, kKeyBytes);
    if (key.later[i].empty() && content != std::string(kKeyBytes, '\0')) {
      key.later[i] = content;
    }
  }
}

// The secret of the lock opens also what version 0.1.1 sealed; a device has
// none of that left to take.
VaultKey Take(const VaultKey& key, std::string_view change,
              const Receiver& receiver, const std::string& whom,
              std::string_view earlier_secret) {
  const auto facts = ReadChange(key.vault_id, key.joining, change);
  if (!facts || facts->number != KeyNumber(key) + 1 ||
      facts->before != ChangeHash(LastChange(key))) {
    Refuse();
  }
  if (facts->earlier &&
      (earlier_secret.empty() || (!key.changes.empty() && !EndsEarlier(key)))) {
    Refuse();
  }
  for (const auto& id : RemovedFrom(key)) {
    if (facts->stay.contains(id)) Refuse();
  }
  auto next = key;
  next.changes.emplace_back(change);
  next.later.emplace_back();
  // Whoever made it may have sealed something else.
  const auto body = Json::parse(BodyOf(change));
  try {
    const auto& sealed = body.at("keys");
    if (!sealed.contains(whom)) return next;
    const auto bytes = Unhex(sealed.at(whom).get<std::string>());
    const auto content = facts->earlier ? EarlierOpenWith(earlier_secret, bytes)
                                        : OpenWith(receiver, bytes);
    if (!content ||
        Hex(Commitment(*content)) != body.at("commitment").get<std::string>()) {
      return next;
    }
    next.later.back() = *content;
    Recall(next, Unhex(body.at("past").get<std::string>()));
  } catch (const std::exception&) {
    // What is damaged stays empty.
  }
  return next;
}

}  // namespace

std::optional<std::string> EarlierOpenWith(std::string_view secret_key,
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

std::string EarlierSealTo(std::string_view public_key,
                          const std::string& secret) {
  std::string sealed(secret.size() + crypto_box_SEALBYTES, '\0');
  if (public_key.size() != crypto_box_PUBLICKEYBYTES ||
      crypto_box_seal(Bytes(sealed), Bytes(secret), secret.size(),
                      Bytes(public_key)) != 0) {
    throw std::runtime_error(Tr("Invalid key"));
  }
  return sealed;
}

std::optional<ChangeFacts> ReadChange(std::string_view vault_id,
                                      std::string_view joining,
                                      std::string_view change) {
  const auto end = change.find('\n');
  if (end == std::string_view::npos || joining.empty()) return std::nullopt;
  try {
    const auto signature = Unhex(std::string(change.substr(0, end)));
    const auto text = BodyOf(change);
    const auto body = Json::parse(text);
    if (body.at("vault").get<std::string>() != vault_id) return std::nullopt;
    ChangeFacts facts;
    facts.number = body.at("number").get<std::uint32_t>();
    facts.before = Unhex(body.at("before").get<std::string>());
    facts.removed = body.at("removed").get<std::string>();
    facts.by = body.at("by").get<std::string>();
    for (const auto& each : body.at("stay")) {
      const auto membership = each.get<std::string>();
      const auto member = ReadMembership(joining, vault_id, membership);
      if (!member) return std::nullopt;
      facts.stay.emplace(member->id, membership);
    }
    std::string signer(joining);
    if (!facts.by.empty()) {
      const auto at = facts.stay.find(facts.by);
      if (at == facts.stay.end()) return std::nullopt;
      signer = ReadMembership(joining, vault_id, at->second)->public_key;
    }
    if (facts.stay.contains(facts.removed)) return std::nullopt;
    if (!IsSigned(signer, Signed(text, 3), signature)) {
      if (!IsSigned(signer, Signed(text, 2), signature)) return std::nullopt;
      facts.earlier = true;
    }
    return facts;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<ChangeFacts> EarlierFacts(std::string_view change) {
  const auto parts = Split(change);
  if (!parts) return std::nullopt;
  try {
    const auto body = Json::parse(parts->body);
    ChangeFacts facts;
    facts.number = body.at("number").get<std::uint32_t>();
    facts.before = Unhex(body.at("before").get<std::string>());
    facts.removed = body.at("removed").get<std::string>();
    facts.by = body.at("by").get<std::string>();
    for (const auto& [id, public_key] : body.at("stay").items()) {
      facts.stay.emplace(id, "");
    }
    return facts;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

bool EndsEarlier(const VaultKey& key) {
  if (key.changes.empty()) return false;
  const auto facts = ReadChange(key.vault_id, key.joining, LastChange(key));
  return !facts || facts->earlier;
}

std::set<std::string> RemovedFrom(const VaultKey& key) {
  std::set<std::string> removed;
  for (const auto& change : key.changes) {
    const auto parts = Split(change);
    const auto body = Json::parse(
        parts ? std::string_view(parts->body) : BodyOf(change), nullptr, false);
    if (body.is_object()) removed.insert(body.value("removed", ""));
  }
  removed.erase("");
  return removed;
}

std::string MakeChange(const VaultKey& key, const Self& signer,
                       const std::vector<std::string>& staying,
                       std::string_view removed) {
  const auto content = RandomBytes(kKeyBytes);
  const auto number = KeyNumber(key) + 1;
  Json keys = {{"lock", Hex(SealTo(key.lock, content))}};
  for (const auto& membership : staying) {
    const auto member = ReadMembership(key.joining, key.vault_id, membership);
    if (!member || member->receiving.empty()) Refuse();
    keys[member->id] = Hex(SealTo(member->receiving, content));
  }
  std::string past;
  for (const auto& each : key.later) {
    past += each.empty() ? std::string(kKeyBytes, '\0') : each;
  }
  const auto body = Json{
      {"vault", key.vault_id},
      {"number", number},
      {"before", Hex(ChangeHash(LastChange(key)))},
      {"removed", removed},
      {"by", signer.public_key == key.joining ? "" : signer.id},
      {"stay", staying},
      {"commitment", Hex(Commitment(content))},
      {"past", Hex(Enclose(content, PastOf(number), past))},
      {"keys", keys}}.dump();
  return Hex(Sign(signer, Signed(body, 3))) + '\n' + body;
}

VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    const Self& self) {
  return Take(key, change, ReceiverOf(self), self.id, {});
}

VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    std::string_view lock_secret) {
  const auto earlier = Split(change);
  if (!earlier) {
    return Take(key, change, LockFrom(lock_secret, key.key), "lock",
                lock_secret);
  }
  // No device makes them any more.
  if (!key.changes.empty() && !Split(LastChange(key))) Refuse();
  auto next = key;
  next.later.push_back(OpenEarlier(key, *earlier, lock_secret));
  next.changes.emplace_back(change);
  return next;
}

bool TellsRemoval(const VaultKey& key, std::string_view change,
                  std::string_view id) {
  if (const auto parts = Split(change)) {
    const auto body = Json::parse(parts->body, nullptr, false);
    return body.is_object() && body.value("removed", "") == id &&
           IsProved(parts->proof, *parts, ProofKey(key));
  }
  const auto facts = ReadChange(key.vault_id, key.joining, change);
  // One from before this device connected does not name it either.
  return facts && facts->number > KeyNumber(key) &&
         !facts->stay.contains(std::string(id));
}

}  // namespace mandua::sync
