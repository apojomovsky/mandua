#pragma once

#include <openssl/evp.h>
#include <openssl/x509.h>

#include <memory>
#include <string>

namespace mandua::sync {

/** @brief Owned private key. */
using PrivateKey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
/** @brief Owned certificate. */
using Certificate = std::unique_ptr<X509, decltype(&X509_free)>;

/** @brief Reads a private key in DER; throws if it is damaged. */
PrivateKey ReadKey(const std::string& der);
/** @brief Reads a certificate in DER; throws if it is damaged. */
Certificate ReadCertificate(const std::string& der);
/** @brief Returns the SHA-256 of a certificate's public key. */
std::string FingerprintOf(const X509* certificate);

}  // namespace mandua::sync
