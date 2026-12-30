// The cryptography we use, all from mbedTLS, which comes with ESP-IDF.
#ifndef OC_CRYPTO_H
#define OC_CRYPTO_H

#include <stddef.h>
#include <stdint.h>

namespace oc {
namespace crypto {

bool hmacSha256(const uint8_t* key, size_t keySize, const uint8_t* data, size_t size, uint8_t out[32]);

// ECDSA on the curve P-256. The key is an uncompressed point, 65 bytes, and the
// signature is r and s, 32 bytes each, over the SHA-256 of the data.
bool signatureIsGood(const uint8_t key[65], const uint8_t* data, size_t size, const uint8_t signature[64]);

// Unpredictable once Wi-Fi is on, which feeds the chip's generator with noise.
void random(uint8_t* out, size_t size);

}  // namespace crypto
}  // namespace oc

#endif
