#include "mandua/sync/vault.h"

#include <sodium.h>

#include <array>
#include <optional>
#include <stdexcept>
#include <vector>

#include "mandua/language.h"

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

constexpr std::size_t kKeyBytes = crypto_aead_xchacha20poly1305_ietf_KEYBYTES;
constexpr std::size_t kNonceBytes =
    crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
constexpr std::size_t kTagBytes = crypto_aead_xchacha20poly1305_ietf_ABYTES;
// A server must not be able to make a device exhaust itself.
constexpr std::uint64_t kMaxOperations = 10;
constexpr std::uint64_t kMaxMemory = 1ULL << 30U;

std::optional<std::string> Open(std::string_view key,
                                std::string_view associated,
                                std::string_view sealed) {
  if (key.size() != kKeyBytes || sealed.size() < kNonceBytes + kTagBytes) {
    return std::nullopt;
  }
  std::string plaintext(sealed.size() - kNonceBytes - kTagBytes, '\0');
  if (crypto_aead_xchacha20poly1305_ietf_decrypt(
          Bytes(plaintext), nullptr, nullptr, Bytes(sealed) + kNonceBytes,
          sealed.size() - kNonceBytes, Bytes(associated), associated.size(),
          Bytes(sealed), Bytes(key)) != 0) {
    return std::nullopt;
  }
  return plaintext;
}

std::string Close(std::string_view key, std::string_view associated,
                  std::string_view plaintext) {
  if (key.size() != kKeyBytes) throw std::invalid_argument(Tr("Invalid key"));
  std::string sealed = RandomBytes(kNonceBytes);
  sealed.resize(kNonceBytes + plaintext.size() + kTagBytes);
  crypto_aead_xchacha20poly1305_ietf_encrypt(
      Bytes(sealed) + kNonceBytes, nullptr, Bytes(plaintext), plaintext.size(),
      Bytes(associated), associated.size(), nullptr, Bytes(sealed), Bytes(key));
  return sealed;
}

std::string PassphraseKey(std::string_view passphrase, std::string_view salt,
                          std::uint64_t operations, std::uint64_t memory) {
  Initialize();
  std::string key(kKeyBytes, '\0');
  if (salt.size() != crypto_pwhash_SALTBYTES || operations > kMaxOperations ||
      memory > kMaxMemory ||
      crypto_pwhash(Bytes(key), key.size(), passphrase.data(),
                    passphrase.size(), Bytes(salt), operations,
                    static_cast<std::size_t>(memory),
                    crypto_pwhash_ALG_ARGON2ID13) != 0) {
    throw std::runtime_error(Tr("Cannot derive a key from the passphrase"));
  }
  return key;
}

std::string FormatRecoveryKey(std::string_view bytes) {
  const std::string hex = Hex(bytes);
  std::string grouped;
  for (std::size_t i = 0; i < hex.size(); i += 8) {
    if (i != 0) grouped += '-';
    grouped += hex.substr(i, 8);
  }
  return grouped;
}

std::optional<std::string> ParseRecoveryKey(std::string_view text) {
  std::string bytes(kKeyBytes, '\0');
  std::size_t length = 0;
  const char* end = nullptr;
  if (sodium_hex2bin(Bytes(bytes), bytes.size(), text.data(), text.size(), "- ",
                     &length, &end) != 0 ||
      length != kKeyBytes || end != text.data() + text.size()) {
    return std::nullopt;
  }
  return bytes;
}

std::string Associated(std::string_view vault_id) {
  return "vault:" + std::string(vault_id);
}

std::string Subkey(const VaultKey& key, std::uint64_t number) {
  Initialize();
  if (key.key.size() != crypto_kdf_KEYBYTES) {
    throw std::invalid_argument(Tr("Invalid vault key"));
  }
  std::string subkey(kKeyBytes, '\0');
  crypto_kdf_derive_from_key(Bytes(subkey), subkey.size(), number, "mandua01",
                             Bytes(key.key));
  return subkey;
}

}  // namespace

void Initialize() {
  if (sodium_init() < 0) {
    throw std::runtime_error(Tr("Cannot initialize cryptography"));
  }
}

std::string RandomBytes(std::size_t size) {
  Initialize();
  std::string bytes(size, '\0');
  randombytes_buf(bytes.data(), bytes.size());
  return bytes;
}

std::string Hex(std::string_view bytes) {
  std::string hex(bytes.size() * 2 + 1, '\0');
  sodium_bin2hex(hex.data(), hex.size(), Bytes(bytes), bytes.size());
  hex.pop_back();
  return hex;
}

std::string Unhex(const std::string& hex) {
  std::string bytes(hex.size() / 2, '\0');
  std::size_t length = 0;
  if (sodium_hex2bin(Bytes(bytes), bytes.size(), hex.data(), hex.size(),
                     nullptr, &length, nullptr) != 0 ||
      length * 2 != hex.size()) {
    throw std::runtime_error(Tr("Invalid hexadecimal field"));
  }
  return bytes;
}

std::string Hash(std::string_view data, std::string_view key) {
  Initialize();
  std::string hash(crypto_generichash_BYTES, '\0');
  crypto_generichash(Bytes(hash), hash.size(), Bytes(data), data.size(),
                     key.empty() ? nullptr : Bytes(key), key.size());
  return hash;
}

NewVault CreateVault(Remote& remote, std::string_view passphrase,
                     KdfCost cost) {
  if (passphrase.size() < 8) {
    throw std::invalid_argument(
        Tr("Use a passphrase of at least 8 characters"));
  }
  const std::string recovery = RandomBytes(kKeyBytes);
  NewVault created{{Hex(RandomBytes(16)), RandomBytes(kKeyBytes)},
                   FormatRecoveryKey(recovery)};
  VaultRecord record;
  record.id = created.key.vault_id;
  record.salt = RandomBytes(crypto_pwhash_SALTBYTES);
  record.operations = cost.operations;
  record.memory = cost.memory;
  const std::string associated = Associated(record.id);
  record.passphrase_wrap = Close(
      PassphraseKey(passphrase, record.salt, cost.operations, cost.memory),
      associated, created.key.key);
  record.recovery_wrap = Close(Hash(recovery, {}), associated, created.key.key);
  if (!remote.CreateVault(record)) {
    throw std::runtime_error(Tr("The server already has a vault"));
  }
  return created;
}

VaultKey UnlockVault(Remote& remote, std::string_view secret) {
  const auto record = remote.Vault();
  if (!record) throw std::runtime_error(Tr("The server has no vault"));
  const std::string associated = Associated(record->id);
  std::optional<std::string> key;
  if (const auto recovery = ParseRecoveryKey(secret)) {
    key = Open(Hash(*recovery, {}), associated, record->recovery_wrap);
  }
  if (!key) {
    key = Open(
        PassphraseKey(secret, record->salt, record->operations, record->memory),
        associated, record->passphrase_wrap);
  }
  if (!key) throw std::runtime_error(Tr("Wrong passphrase or recovery key"));
  return {record->id, *key};
}

std::string ObjectId(const VaultKey& key, std::string_view path) {
  return Hex(Hash(path, Subkey(key, 2)));
}

std::string Seal(const VaultKey& key, std::string_view object_id,
                 std::string_view plaintext) {
  return Close(Subkey(key, 1), object_id, plaintext);
}

std::string Unseal(const VaultKey& key, std::string_view object_id,
                   std::string_view sealed) {
  auto plaintext = Open(Subkey(key, 1), object_id, sealed);
  if (!plaintext) {
    throw std::runtime_error(Tr("The server returned altered content"));
  }
  return *std::move(plaintext);
}

}  // namespace mandua::sync
