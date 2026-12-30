#include "crypto.h"

#include "esp_random.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"

namespace oc {
namespace crypto {

bool hmacSha256(const uint8_t* key, size_t keySize, const uint8_t* data, size_t size, uint8_t out[32]) {
  return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, keySize, data, size, out) == 0;
}

bool signatureIsGood(const uint8_t key[65], const uint8_t* data, size_t size, const uint8_t signature[64]) {
  uint8_t hash[32];
  mbedtls_ecp_group group;
  mbedtls_ecp_point point;
  mbedtls_mpi r;
  mbedtls_mpi s;
  mbedtls_ecp_group_init(&group);
  mbedtls_ecp_point_init(&point);
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  const bool good = mbedtls_sha256(data, size, hash, 0) == 0 &&
                    mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
                    mbedtls_ecp_point_read_binary(&group, &point, key, 65) == 0 &&
                    mbedtls_ecp_check_pubkey(&group, &point) == 0 &&
                    mbedtls_mpi_read_binary(&r, signature, 32) == 0 &&
                    mbedtls_mpi_read_binary(&s, signature + 32, 32) == 0 &&
                    mbedtls_ecdsa_verify(&group, hash, sizeof hash, &point, &r, &s) == 0;
  mbedtls_mpi_free(&s);
  mbedtls_mpi_free(&r);
  mbedtls_ecp_point_free(&point);
  mbedtls_ecp_group_free(&group);
  return good;
}

void random(uint8_t* out, size_t size) { esp_fill_random(out, size); }

}  // namespace crypto
}  // namespace oc
