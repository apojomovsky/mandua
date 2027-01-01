#include "mandua/sync/connection.h"

#include <sodium.h>

#include <stdexcept>

#include "mandua/language.h"

#include "sync/crypto.h"
#include "sync/reach.h"

namespace mandua::sync {
namespace {

constexpr std::string_view kScheme = "mandua://";
constexpr std::string_view kHttps = "https://";
constexpr std::size_t kFingerprintBytes = 32;
constexpr std::size_t kTokenBytes = 16;
constexpr std::size_t kChangeBytes = 16;
constexpr std::size_t kSecretBytes =
    kFingerprintBytes + kTokenBytes + kChangeBytes;
constexpr std::size_t kIdBytes = 32;
// Between the relays, and after them.
constexpr char kNext = ',';
constexpr char kEnd = '~';
constexpr int kAlphabet = sodium_base64_VARIANT_URLSAFE_NO_PADDING;

// Base64 without padding.
constexpr std::size_t LettersFor(std::size_t bytes) {
  return (bytes * 4 + 2) / 3;
}

std::string_view Trim(std::string_view text) {
  constexpr std::string_view blank = " \t\r\n";
  const auto first = text.find_first_not_of(blank);
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(blank) - first + 1);
}

}  // namespace

bool LooksLikeCode(std::string_view text) {
  return Trim(text).starts_with(kScheme);
}

std::string NewInvitation() {
  return Hex(RandomBytes(kTokenBytes));
}

std::string ConnectionCode(const ServerAccess& server) {
  std::string token;
  try {
    token = Unhex(server.token);
  } catch (const std::runtime_error&) {
    token.clear();
  }
  if (!server.url.starts_with(kHttps) ||
      server.fingerprint.size() != kFingerprintBytes ||
      token.size() != kTokenBytes) {
    throw std::invalid_argument(
        Tr("Your always-on device has no connection code"));
  }
  auto change = server.last_change;
  change.resize(kChangeBytes, '\0');
  std::string secret = server.fingerprint + token + change;
  // They go before, as what is last has a known size: a code that is cut does
  // not pass for one without some of them.
  std::string relays;
  for (const auto& relay : server.away.relays) {
    if (!relays.empty()) relays += kNext;
    relays += relay.starts_with(kHttps) ? relay.substr(kHttps.size()) : relay;
  }
  if (!relays.empty()) {
    relays += kEnd;
    secret += Unhex(server.away.id);
  }
  std::string letters(LettersFor(secret.size()) + 1, '\0');
  sodium_bin2base64(letters.data(), letters.size(), Bytes(secret),
                    secret.size(), kAlphabet);
  letters.pop_back();
  std::string address = server.url.substr(kHttps.size());
  while (address.ends_with('/')) address.pop_back();
  const std::string code =
      std::string(kScheme) + address + "/#" + relays + letters;
  // Refuses an address that would not be read back.
  static_cast<void>(ParseConnectionCode(code));
  return code;
}

ServerAccess ParseConnectionCode(std::string_view code) {
  code = Trim(code);
  if (!code.starts_with(kScheme)) {
    throw std::invalid_argument(Tr("A connection code starts with mandua://"));
  }
  code.remove_prefix(kScheme.size());
  const auto mark = code.find('#');
  auto letters = mark == std::string_view::npos ? "" : code.substr(mark + 1);
  Away away;
  if (const auto end = letters.find(kEnd); end != std::string_view::npos) {
    auto rest = letters.substr(0, end);
    while (true) {
      const auto next = rest.find(kNext);
      const auto relay = rest.substr(0, next);
      away.relays.push_back(
          std::string(relay.starts_with("http://") ? "" : kHttps) +
          std::string(relay));
      if (next == std::string_view::npos) break;
      rest.remove_prefix(next + 1);
    }
    away.chosen = true;
    letters.remove_prefix(end + 1);
  }
  std::string secret(kSecretBytes + (away.chosen ? kIdBytes : 0), '\0');
  std::size_t size = 0;
  auto address = code.substr(0, mark);
  while (address.ends_with('/')) address.remove_suffix(1);
  if (address.empty() ||
      address.find_first_of("@? \t\r\n") != std::string::npos ||
      !AreRelays(away.relays) || letters.size() != LettersFor(secret.size()) ||
      sodium_base642bin(Bytes(secret), secret.size(), letters.data(),
                        letters.size(), nullptr, &size, nullptr,
                        kAlphabet) != 0 ||
      size != secret.size()) {
    throw std::invalid_argument(
        Tr("The connection code is not complete; copy all of it"));
  }
  auto change = secret.substr(kFingerprintBytes + kTokenBytes, kChangeBytes);
  if (away.chosen) away.id = Hex(std::string_view(secret).substr(kSecretBytes));
  // As the server writes it, which is not to be believed about this.
  if (change == std::string(kChangeBytes, '\0')) change.clear();
  return {std::string(kHttps) + std::string(address),
          Hex(std::string_view(secret).substr(kFingerprintBytes, kTokenBytes)),
          false,
          secret.substr(0, kFingerprintBytes),
          change,
          away};
}

}  // namespace mandua::sync
