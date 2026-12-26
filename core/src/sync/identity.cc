#include "mandua/sync/identity.h"

#include <openssl/ec.h>
#include <openssl/sha.h>

#include <stdexcept>

#include "mandua/language.h"

#include "sync/crypto.h"
#include "sync/tls.h"

namespace mandua::sync {
namespace {

void Require(bool done) {
  if (!done) throw std::runtime_error(Tr("Cannot make or read a certificate"));
}

// Calls an OpenSSL encoder twice: for the size and for the bytes.
template <typename Encoder, typename Object>
std::string Encode(Encoder encoder, Object* object) {
  const int size = encoder(object, nullptr);
  Require(size > 0);
  std::string der(static_cast<std::size_t>(size), '\0');
  auto* end = Bytes(der);
  Require(encoder(object, &end) == size);
  return der;
}

}  // namespace

PrivateKey ReadKey(const std::string& der) {
  const auto* at = Bytes(std::string_view(der));
  PrivateKey key(
      d2i_AutoPrivateKey(nullptr, &at, static_cast<long>(der.size())),
      EVP_PKEY_free);
  Require(key != nullptr);
  return key;
}

Certificate ReadCertificate(const std::string& der) {
  const auto* at = Bytes(std::string_view(der));
  Certificate certificate(d2i_X509(nullptr, &at, static_cast<long>(der.size())),
                          X509_free);
  Require(certificate != nullptr);
  return certificate;
}

std::string FingerprintOf(const X509* certificate) {
  const auto key = Encode(i2d_X509_PUBKEY, X509_get_X509_PUBKEY(certificate));
  std::string digest(SHA256_DIGEST_LENGTH, '\0');
  SHA256(Bytes(std::string_view(key)), key.size(), Bytes(digest));
  return digest;
}

Identity NewIdentity() {
  Initialize();
  const PrivateKey key(EVP_EC_gen("P-256"), EVP_PKEY_free);
  Require(key != nullptr);
  const Certificate certificate(X509_new(), X509_free);
  auto* x509 = certificate.get();
  Require(x509 != nullptr);
  // Devices compare the key only, so the rest just has to be well formed and
  // not expire.
  auto* name = X509_get_subject_name(x509);
  Require(
      X509_set_version(x509, X509_VERSION_3) == 1 &&
      ASN1_INTEGER_set(X509_get_serialNumber(x509), 1) == 1 &&
      ASN1_TIME_set_string(X509_getm_notBefore(x509), "20200101000000Z") == 1 &&
      ASN1_TIME_set_string(X509_getm_notAfter(x509), "99991231235959Z") == 1 &&
      X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                                 Bytes(std::string_view("mandua")), 6, -1,
                                 0) == 1 &&
      X509_set_issuer_name(x509, name) == 1 &&
      X509_set_pubkey(x509, key.get()) == 1 &&
      X509_sign(x509, key.get(), EVP_sha256()) > 0);
  return {Hex(RandomBytes(16)), Encode(i2d_PrivateKey, key.get()),
          Encode(i2d_X509, x509)};
}

std::string Fingerprint(const Identity& identity) {
  return FingerprintOf(ReadCertificate(identity.certificate).get());
}

}  // namespace mandua::sync
