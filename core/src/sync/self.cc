#include "sync/self.h"

#include <sodium.h>

#include <stdexcept>

#include "mandua/language.h"

#include "sync/crypto.h"
#include "sync/secret_files.h"

namespace mandua::sync {
namespace {

// Folder of the private keys, among the secrets of the user.
constexpr const char* kKeys = "devices";
// Setting of the folder.
constexpr const char* kDevice = "device";
constexpr std::size_t kIdBytes = 16;

}  // namespace

std::string IdOf(std::string_view public_key) {
  return Hex(Hash(public_key, {}).substr(0, kIdBytes));
}

Self FromSeed(const std::string& seed) {
  Initialize();
  if (seed.size() != crypto_sign_SEEDBYTES) {
    throw std::runtime_error(Tr("The key of this device is damaged"));
  }
  Self self;
  self.public_key.resize(crypto_sign_PUBLICKEYBYTES);
  self.secret_key.resize(crypto_sign_SECRETKEYBYTES);
  crypto_sign_seed_keypair(Bytes(self.public_key), Bytes(self.secret_key),
                           Bytes(seed));
  self.id = IdOf(self.public_key);
  return self;
}

Receiver ReceiverOf(const Self& self) {
  std::string seed(crypto_sign_SEEDBYTES, '\0');
  crypto_sign_ed25519_sk_to_seed(Bytes(seed), Bytes(self.secret_key));
  return ReceiverFrom(Hash("mandua receiving 2", seed));
}

std::optional<Self> FindSelf(const State& state, std::string_view vault_id) {
  const auto name = state.Setting(kDevice);
  const auto json = name ? ReadSecret(kKeys, *name) : std::nullopt;
  if (!json || json->value("vault_id", "") != vault_id) return std::nullopt;
  return FromSeed(Unhex(json->value("seed", "")));
}

void KeepSelf(State& state, std::string_view vault_id,
              const std::string& seed) {
  const auto before = state.Setting(kDevice);
  const auto name = NewSecretName();
  WriteSecret(kKeys, name, {{"vault_id", vault_id}, {"seed", Hex(seed)}});
  state.Set(kDevice, name);
  // The others do not know the new one yet.
  state.Drop("checked_in");
  if (before) RemoveSecret(kKeys, *before);
}

Self MakeSelf(State& state, std::string_view vault_id) {
  const auto seed = RandomBytes(crypto_sign_SEEDBYTES);
  KeepSelf(state, vault_id, seed);
  return FromSeed(seed);
}

std::string Sign(const Self& self, std::string_view text) {
  std::string signature(crypto_sign_BYTES, '\0');
  crypto_sign_detached(Bytes(signature), nullptr, Bytes(text), text.size(),
                       Bytes(self.secret_key));
  return signature;
}

bool IsSigned(std::string_view public_key, std::string_view text,
              std::string_view signature) {
  return public_key.size() == crypto_sign_PUBLICKEYBYTES &&
         signature.size() == crypto_sign_BYTES &&
         crypto_sign_verify_detached(Bytes(signature), Bytes(text), text.size(),
                                     Bytes(public_key)) == 0;
}

}  // namespace mandua::sync
