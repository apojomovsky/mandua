#include "mandua/sync/vault.h"

#include <sodium.h>

#include <array>
#include <optional>
#include <stdexcept>
#include <vector>

#include "mandua/language.h"

#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/membership.h"

namespace mandua::sync {
namespace {

constexpr std::size_t kKeyBytes = crypto_aead_xchacha20poly1305_ietf_KEYBYTES;
constexpr std::size_t kNonceBytes =
    crypto_aead_xchacha20poly1305_ietf_NPUBBYTES;
constexpr std::size_t kTagBytes = crypto_aead_xchacha20poly1305_ietf_ABYTES;
// A server must not be able to make a device exhaust itself.
constexpr std::uint64_t kMaxOperations = 10;
constexpr std::uint64_t kMaxMemory = 1ULL << 30U;
// What is sealed begins with this and the number of its key.
constexpr std::string_view kMark = "\1MK";
constexpr std::size_t kHeadBytes = kMark.size() + 4;
// What the lock and the key that lets devices in come from.
constexpr std::size_t kLockSecretBytes = 32;

}  // namespace

std::optional<std::string> Disclose(std::string_view key,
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

std::string Enclose(std::string_view key, std::string_view associated,
                    std::string_view plaintext) {
  if (key.size() != kKeyBytes) throw std::invalid_argument(Tr("Invalid key"));
  std::string sealed = RandomBytes(kNonceBytes);
  sealed.resize(kNonceBytes + plaintext.size() + kTagBytes);
  crypto_aead_xchacha20poly1305_ietf_encrypt(
      Bytes(sealed) + kNonceBytes, nullptr, Bytes(plaintext), plaintext.size(),
      Bytes(associated), associated.size(), nullptr, Bytes(sealed), Bytes(key));
  return sealed;
}

namespace {

// Only for the key that a shared secret gives, which is used once.
constexpr std::string_view kSealed = "mandua sealed key 2";

// Everything that was sent is in it, so nothing of it can be another.
std::string SharedKey(std::string_view shared, std::string_view sent,
                      std::string_view public_key) {
  return Hash(
      std::string(kSealed) + std::string(sent) + std::string(public_key),
      shared);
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

// The lock is bound too, so that the server cannot put another in its place.
std::string Associated(std::string_view vault_id, std::string_view lock) {
  return "vault:" + std::string(vault_id) + ":" + Hex(lock);
}

std::string Subkey(const VaultKey& key, std::uint64_t number) {
  Initialize();
  if (key.key.size() != crypto_kdf_KEYBYTES) {
    throw std::invalid_argument(Tr("That is not a recovery key"));
  }
  std::string subkey(kKeyBytes, '\0');
  crypto_kdf_derive_from_key(Bytes(subkey), subkey.size(), number, "mandua01",
                             Bytes(key.key));
  return subkey;
}

std::string ContentKey(const VaultKey& key, std::uint32_t number) {
  return number == 1 ? Subkey(key, 1) : key.later.at(number - 2);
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
      length * 2 != hex.size() ||
      // The same bytes are always written in the same way.
      Hex(bytes) != hex) {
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

namespace {}  // namespace

Receiver ReceiverFrom(std::string_view seed) {
  Initialize();
  if (seed.size() != crypto_kem_SEEDBYTES) {
    throw std::invalid_argument(Tr("Invalid key"));
  }
  Receiver receiver{std::string(crypto_kem_PUBLICKEYBYTES, '\0'),
                    std::string(crypto_kem_SECRETKEYBYTES, '\0')};
  if (crypto_kem_seed_keypair(Bytes(receiver.public_key),
                              Bytes(receiver.secret_key), Bytes(seed)) != 0) {
    throw std::runtime_error(Tr("Cannot initialize cryptography"));
  }
  return receiver;
}

// A vault of version 0.1.1 published the X25519 half of its secret, which a
// quantum computer turns into the secret. The key of the vault, which is never
// sent, is what it would lack.
Receiver LockFrom(std::string_view lock_secret, std::string_view vault_key) {
  return ReceiverFrom(
      Hash("mandua lock 2" + std::string(lock_secret), vault_key));
}

bool IsReceiving(std::string_view public_key) {
  return public_key.size() == crypto_kem_PUBLICKEYBYTES;
}

bool IsCurrent(const VaultKey& key) {
  return !key.joining.empty() && IsReceiving(key.lock);
}

std::string SealTo(std::string_view public_key, std::string_view secret) {
  std::string sent(crypto_kem_CIPHERTEXTBYTES, '\0');
  std::string shared(crypto_kem_SHAREDSECRETBYTES, '\0');
  if (!IsReceiving(public_key) ||
      crypto_kem_enc(Bytes(sent), Bytes(shared), Bytes(public_key)) != 0) {
    throw std::runtime_error(Tr("Invalid key"));
  }
  return sent + Enclose(SharedKey(shared, sent, public_key), kSealed, secret);
}

std::optional<std::string> OpenWith(const Receiver& receiver,
                                    std::string_view sealed) {
  std::string shared(crypto_kem_SHAREDSECRETBYTES, '\0');
  if (receiver.secret_key.size() != crypto_kem_SECRETKEYBYTES ||
      sealed.size() !=
          crypto_kem_CIPHERTEXTBYTES + kNonceBytes + kKeyBytes + kTagBytes ||
      crypto_kem_dec(Bytes(shared), Bytes(sealed),
                     Bytes(receiver.secret_key)) != 0) {
    return std::nullopt;
  }
  const auto sent = sealed.substr(0, crypto_kem_CIPHERTEXTBYTES);
  return Disclose(SharedKey(shared, sent, receiver.public_key), kSealed,
                  sealed.substr(sent.size()));
}

namespace {

// What the passphrase and the recovery key open: the secret of the lock, and
// the key of the vault.
VaultRecord Lock(const VaultKey& key, std::string_view lock_secret,
                 std::string_view recovery, std::string_view passphrase,
                 KdfCost cost) {
  VaultRecord record;
  record.id = key.vault_id;
  record.salt = RandomBytes(crypto_pwhash_SALTBYTES);
  record.operations = cost.operations;
  record.memory = cost.memory;
  record.lock = key.lock;
  record.joining = key.joining;
  const auto associated = Associated(record.id, record.lock);
  const auto secrets = std::string(lock_secret) + key.key;
  record.passphrase_wrap = Enclose(
      PassphraseKey(passphrase, record.salt, cost.operations, cost.memory),
      associated, secrets);
  record.recovery_wrap = Enclose(Hash(recovery, {}), associated, secrets);
  return record;
}

}  // namespace

NewVault CreateVault(Remote& remote, std::string_view passphrase, KdfCost cost,
                     std::string* lock_secret) {
  if (passphrase.size() < 8) {
    throw std::invalid_argument(
        Tr("Use a passphrase of at least 8 characters"));
  }
  const std::string recovery = RandomBytes(kKeyBytes);
  NewVault created{{Hex(RandomBytes(16)), RandomBytes(kKeyBytes)},
                   FormatRecoveryKey(recovery)};
  const auto secret = RandomBytes(kLockSecretBytes);
  created.key.lock = LockFrom(secret, created.key.key).public_key;
  created.key.joining = JoiningKey(secret).public_key;
  if (!remote.CreateVault(
          Lock(created.key, secret, recovery, passphrase, cost))) {
    throw std::runtime_error(
        Tr("Your always-on device already holds the notes of another folder. "
           "Use a device that holds none."));
  }
  if (lock_secret != nullptr) *lock_secret = secret;
  return created;
}

VaultKey UnlockVault(Remote& remote, std::string_view secret,
                     std::string_view last, std::string* lock_secret) {
  const auto record = remote.Vault();
  if (!record)
    throw std::runtime_error(Tr("Your always-on device holds no notes yet"));
  if (record->lock.empty()) {
    throw std::runtime_error(
        Tr("Your always-on device has its data in a form from before version "
           "0.1.0, which is not read any more. Set it up anew: your notes are "
           "on your devices"));
  }
  const auto associated = Associated(record->id, record->lock);
  std::optional<std::string> opened;
  if (const auto recovery = ParseRecoveryKey(secret)) {
    opened = Disclose(Hash(*recovery, {}), associated, record->recovery_wrap);
  }
  if (!opened) {
    opened = Disclose(
        PassphraseKey(secret, record->salt, record->operations, record->memory),
        associated, record->passphrase_wrap);
  }
  if (!opened) {
    throw WrongSecret(Tr("That is not the passphrase of your notes"));
  }
  if (opened->size() != kLockSecretBytes + kKeyBytes) {
    throw std::runtime_error(Tr("What arrived is damaged, and was not used"));
  }
  const auto half = opened->substr(0, kLockSecretBytes);
  VaultKey key{record->id, opened->substr(kLockSecretBytes)};
  // Never the ones that the server says.
  key.lock = LockFrom(half, key.key).public_key;
  key.joining = JoiningKey(half).public_key;
  bool found = last.empty() || last == ChangeHash({});
  for (const auto& change : remote.Changes()) {
    key = TakeChange(key, change, half);
    found = found || last == ChangeHash(change);
  }
  if (!found) {
    throw std::runtime_error(
        Tr("Your always-on device does not know of a device that was removed. "
           "Was it restored from a backup? Remove that device again, and use a "
           "new code"));
  }
  if (lock_secret != nullptr) *lock_secret = half;
  return key;
}

std::uint32_t KeyNumber(const VaultKey& key) {
  return static_cast<std::uint32_t>(key.later.size()) + 1;
}

std::uint32_t KeyNumberOf(std::string_view sealed) {
  if (!sealed.starts_with(kMark) || sealed.size() < kHeadBytes) return 1;
  std::uint32_t number = 0;
  for (std::size_t i = kMark.size(); i < kHeadBytes; ++i) {
    number = (number << 8U) | static_cast<unsigned char>(sealed[i]);
  }
  return number;
}

std::string LastChange(const VaultKey& key) {
  return key.changes.empty() ? "" : key.changes.back();
}

std::string ChangeHash(std::string_view change) {
  return Hash(change, {}).substr(0, 16);
}

std::string LegacySeal(const VaultKey& key, std::string_view object_id,
                       std::string_view plaintext) {
  return Enclose(ContentKey(key, 1), object_id, plaintext);
}

std::string ProofKey(const VaultKey& key) {
  return Subkey(key, 3);
}

std::string CurrentProofKey(const VaultKey& key) {
  return Hash("mandua change", ContentKey(key, KeyNumber(key)));
}

std::string ObjectId(const VaultKey& key, std::string_view path) {
  return Hex(Hash(path, Subkey(key, 2)));
}

std::string Seal(const VaultKey& key, std::string_view object_id,
                 std::string_view plaintext) {
  std::string head(kMark);
  const auto number = KeyNumber(key);
  for (int shift = 24; shift >= 0; shift -= 8) {
    head += static_cast<char>((number >> shift) & 0xffU);
  }
  return head + Enclose(ContentKey(key, number), head + std::string(object_id),
                        plaintext);
}

std::string Unseal(const VaultKey& key, std::string_view object_id,
                   std::string_view sealed) {
  std::optional<std::string> plaintext;
  if (sealed.starts_with(kMark) && sealed.size() >= kHeadBytes) {
    const auto number = KeyNumberOf(sealed);
    if (number >= 1 && number <= KeyNumber(key)) {
      const auto head = std::string(sealed.substr(0, kHeadBytes));
      plaintext =
          Disclose(ContentKey(key, number), head + std::string(object_id),
                   sealed.substr(kHeadBytes));
    }
  }
  // Earlier versions put no number, and theirs may look like one by chance.
  if (!plaintext) plaintext = Disclose(ContentKey(key, 1), object_id, sealed);
  if (!plaintext && KeyNumberOf(sealed) > KeyNumber(key)) {
    throw KeysChanged(Tr("A device was removed; synchronize again"));
  }
  if (!plaintext) {
    throw std::runtime_error(Tr("What arrived is damaged, and was not used"));
  }
  return *std::move(plaintext);
}

}  // namespace mandua::sync
