#ifndef __CRYPTO__
#define __CRYPTO__
/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <zephyr/kernel.h>
#include <psa/crypto.h>
/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define SHA256_LEN          PSA_HASH_LENGTH(PSA_ALG_SHA_256) /* 32 */
#define CRYPTO_KEY_TYPE     PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1)
#define CRYPTO_KEY_BITS     256
#define CRYPTO_PUBKEY_LEN   PSA_EXPORT_PUBLIC_KEY_OUTPUT_SIZE(CRYPTO_KEY_TYPE, CRYPTO_KEY_BITS) /* 65 */

#define CRYPTO_NONCE_LEN    12
#define CRYPTO_TAG_LEN      PSA_AEAD_TAG_LENGTH(PSA_KEY_TYPE_AES, 256, PSA_ALG_GCM) /* 16 */
#define CRYPTO_HDR_LEN      (CRYPTO_PUBKEY_LEN + CRYPTO_NONCE_LEN)

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */


/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int crypto_provision_key(void);
int crypto_get_sha256(const uint8_t *data, size_t len, uint8_t hash[SHA256_LEN]);
int crypto_sha256_start(k_timeout_t timeout);
int crypto_sha256_update(const uint8_t *data, size_t len);
int crypto_sha256_done(uint8_t hash[SHA256_LEN]);
int crypto_get_public_key(uint8_t *pub, size_t pub_size, size_t *pub_len);
int crypto_derive_aes_key(const uint8_t eph_pub[CRYPTO_PUBKEY_LEN]);
int crypto_destroy_aes_key(void);
int crypto_decrypt(const uint8_t nonce[CRYPTO_NONCE_LEN],
		   const uint8_t *aad, size_t aad_len,
		   const uint8_t *ct, size_t ct_len,
		   uint8_t *out, size_t out_size, size_t *out_len);

/* ============================================================================================== */
#endif
