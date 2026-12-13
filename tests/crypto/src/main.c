/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <errno.h>
#include <string.h>
#include <zephyr/ztest.h>

#include "crypto.h"

/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define MSG_MAX_LEN 64U

/* Message as produced by the host: ephemeral public key, nonce, ciphertext with tag */
struct ecies_msg {
	uint8_t eph_pub[CRYPTO_PUBKEY_LEN];
	uint8_t nonce[CRYPTO_NONCE_LEN];
	uint8_t ct[MSG_MAX_LEN + PSA_AEAD_TAG_MAX_SIZE];
	size_t ct_len;
};

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */
/* FIPS 180-2 test vector: SHA-256("abc") */
static const uint8_t sha256_abc_msg[] = {'a', 'b', 'c'};
static const uint8_t sha256_abc[SHA256_LEN] = {
	0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
	0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
};

static const uint8_t plaintext[] = "firmware image chunk";
static const uint8_t aad[] = {0x01, 0x00, 0x20, 0x00};

/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */
/*
 * Host side of the scheme: ephemeral P-256 key, ECDH with the device key,
 * HKDF-SHA256 (salt = ephemeral public key || device public key), AES-256-GCM.
 */
static void host_encrypt(const uint8_t *ad, size_t ad_len, const uint8_t *pt, size_t pt_len,
			 struct ecies_msg *msg)
{
	static const uint8_t kdf_info[] = "ESWDP-v1 ECIES P-256 HKDF-SHA256 AES-256-GCM";
	psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	uint8_t salt[2 * CRYPTO_PUBKEY_LEN];
	psa_key_id_t eph_key;
	psa_key_id_t aes_key;
	size_t len;

	psa_set_key_type(&attr, CRYPTO_KEY_TYPE);
	psa_set_key_bits(&attr, CRYPTO_KEY_BITS);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_DERIVE);
	psa_set_key_algorithm(&attr, PSA_ALG_ECDH);
	zassert_equal(psa_generate_key(&attr, &eph_key), PSA_SUCCESS);
	zassert_equal(psa_export_public_key(eph_key, msg->eph_pub, sizeof(msg->eph_pub), &len),
		      PSA_SUCCESS);

	memcpy(salt, msg->eph_pub, CRYPTO_PUBKEY_LEN);
	zassert_ok(crypto_get_public_key(&salt[CRYPTO_PUBKEY_LEN], CRYPTO_PUBKEY_LEN, &len));

	zassert_equal(psa_key_derivation_setup(&op, PSA_ALG_KEY_AGREEMENT(PSA_ALG_ECDH,
					       PSA_ALG_HKDF(PSA_ALG_SHA_256))), PSA_SUCCESS);
	zassert_equal(psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT,
						     salt, sizeof(salt)), PSA_SUCCESS);
	zassert_equal(psa_key_derivation_key_agreement(&op, PSA_KEY_DERIVATION_INPUT_SECRET, eph_key,
						       &salt[CRYPTO_PUBKEY_LEN], CRYPTO_PUBKEY_LEN),
		      PSA_SUCCESS);
	zassert_equal(psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_INFO,
						     kdf_info, sizeof(kdf_info) - 1U), PSA_SUCCESS);

	psa_reset_key_attributes(&attr);
	psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
	psa_set_key_bits(&attr, 256U);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT);
	psa_set_key_algorithm(&attr, PSA_ALG_GCM);
	zassert_equal(psa_key_derivation_output_key(&attr, &op, &aes_key), PSA_SUCCESS);
	zassert_equal(psa_key_derivation_abort(&op), PSA_SUCCESS);
	zassert_equal(psa_destroy_key(eph_key), PSA_SUCCESS);

	memset(msg->nonce, 0xA5, sizeof(msg->nonce));
	zassert_equal(psa_aead_encrypt(aes_key, PSA_ALG_GCM, msg->nonce, sizeof(msg->nonce),
				       ad, ad_len, pt, pt_len, msg->ct, sizeof(msg->ct),
				       &msg->ct_len), PSA_SUCCESS);
	zassert_equal(psa_destroy_key(aes_key), PSA_SUCCESS);
}

/* ============================================================================================== */
/*                                              TESTS                                             */
ZTEST(crypto, test_sha256)
{
	uint8_t hash[SHA256_LEN];

	zassert_ok(crypto_get_sha256(sha256_abc_msg, sizeof(sha256_abc_msg), hash));
	zassert_mem_equal(hash, sha256_abc, SHA256_LEN);
}

ZTEST(crypto, test_sha256_empty)
{
	static const uint8_t expected[SHA256_LEN] = {
		0xe3, 0xb0, 0xc4, 0x42, 0x98, 0xfc, 0x1c, 0x14, 0x9a, 0xfb, 0xf4,
		0xc8, 0x99, 0x6f, 0xb9, 0x24, 0x27, 0xae, 0x41, 0xe4, 0x64, 0x9b,
		0x93, 0x4c, 0xa4, 0x95, 0x99, 0x1b, 0x78, 0x52, 0xb8, 0x55,
	};
	uint8_t hash[SHA256_LEN];

	zassert_ok(crypto_get_sha256(NULL, 0U, hash));
	zassert_mem_equal(hash, expected, SHA256_LEN);
}

ZTEST(crypto, test_sha256_invalid_args)
{
	uint8_t hash[SHA256_LEN];

	zassert_equal(crypto_get_sha256(NULL, 1U, hash), -EINVAL);
	zassert_equal(crypto_get_sha256(sha256_abc_msg, sizeof(sha256_abc_msg), NULL), -EINVAL);
}

ZTEST(crypto, test_sha256_multipart)
{
	uint8_t hash[SHA256_LEN];

	zassert_ok(crypto_sha256_start(K_NO_WAIT));
	zassert_ok(crypto_sha256_update(sha256_abc_msg, 1U));
	zassert_ok(crypto_sha256_update(&sha256_abc_msg[1], sizeof(sha256_abc_msg) - 1U));
	zassert_ok(crypto_sha256_done(hash));
	zassert_mem_equal(hash, sha256_abc, SHA256_LEN);
}

ZTEST(crypto, test_public_key)
{
	uint8_t pub[CRYPTO_PUBKEY_LEN];
	uint8_t pub_again[CRYPTO_PUBKEY_LEN];
	size_t len;

	zassert_ok(crypto_provision_key());
	zassert_ok(crypto_get_public_key(pub, sizeof(pub), &len));
	zassert_equal(len, CRYPTO_PUBKEY_LEN);
	zassert_equal(pub[0], 0x04U, "Not an uncompressed point");

	/* Provisioning again must keep the stored key */
	zassert_ok(crypto_provision_key());
	zassert_ok(crypto_get_public_key(pub_again, sizeof(pub_again), &len));
	zassert_mem_equal(pub_again, pub, sizeof(pub));
}

ZTEST(crypto, test_public_key_invalid_args)
{
	uint8_t pub[CRYPTO_PUBKEY_LEN];
	size_t len;

	zassert_equal(crypto_get_public_key(NULL, sizeof(pub), &len), -EINVAL);
	zassert_equal(crypto_get_public_key(pub, sizeof(pub), NULL), -EINVAL);
	zassert_equal(crypto_get_public_key(pub, sizeof(pub) - 1U, &len), -ENOBUFS);
}

ZTEST(crypto, test_decrypt)
{
	struct ecies_msg msg;
	uint8_t out[sizeof(plaintext)];
	size_t out_len;

	zassert_ok(crypto_provision_key());
	host_encrypt(aad, sizeof(aad), plaintext, sizeof(plaintext), &msg);

	zassert_ok(crypto_decrypt(msg.eph_pub, msg.nonce, aad, sizeof(aad), msg.ct, msg.ct_len,
				  out, sizeof(out), &out_len));
	zassert_equal(out_len, sizeof(plaintext));
	zassert_mem_equal(out, plaintext, sizeof(plaintext));
}

ZTEST(crypto, test_decrypt_tampered)
{
	static const uint8_t zeros[sizeof(plaintext)];
	uint8_t bad_aad[sizeof(aad)];
	uint8_t out[sizeof(plaintext)];
	struct ecies_msg msg;
	size_t out_len;

	zassert_ok(crypto_provision_key());
	host_encrypt(aad, sizeof(aad), plaintext, sizeof(plaintext), &msg);

	/* Ciphertext: no plaintext may be released */
	msg.ct[0] ^= 0x01U;
	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, aad, sizeof(aad), msg.ct, msg.ct_len,
				     out, sizeof(out), &out_len), -EBADMSG);
	zassert_equal(out_len, 0U);
	zassert_mem_equal(out, zeros, sizeof(out));
	msg.ct[0] ^= 0x01U;

	/* Tag */
	msg.ct[msg.ct_len - 1U] ^= 0x01U;
	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, aad, sizeof(aad), msg.ct, msg.ct_len,
				     out, sizeof(out), &out_len), -EBADMSG);
	msg.ct[msg.ct_len - 1U] ^= 0x01U;

	/* Nonce */
	msg.nonce[0] ^= 0x01U;
	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, aad, sizeof(aad), msg.ct, msg.ct_len,
				     out, sizeof(out), &out_len), -EBADMSG);
	msg.nonce[0] ^= 0x01U;

	/* Associated data */
	memcpy(bad_aad, aad, sizeof(aad));
	bad_aad[0] ^= 0x01U;
	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, bad_aad, sizeof(bad_aad), msg.ct,
				     msg.ct_len, out, sizeof(out), &out_len), -EBADMSG);

	/* The restored message still decrypts */
	zassert_ok(crypto_decrypt(msg.eph_pub, msg.nonce, aad, sizeof(aad), msg.ct, msg.ct_len,
				  out, sizeof(out), &out_len));
}

ZTEST(crypto, test_decrypt_invalid_args)
{
	uint8_t out[sizeof(plaintext)];
	struct ecies_msg msg;
	size_t out_len;

	zassert_ok(crypto_provision_key());
	host_encrypt(NULL, 0U, plaintext, sizeof(plaintext), &msg);

	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, NULL, 0U, msg.ct, CRYPTO_TAG_LEN - 1U,
				     out, sizeof(out), &out_len), -EINVAL);
	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, NULL, 1U, msg.ct, msg.ct_len,
				     out, sizeof(out), &out_len), -EINVAL);
	zassert_equal(crypto_decrypt(msg.eph_pub, msg.nonce, NULL, 0U, msg.ct, msg.ct_len,
				     out, sizeof(out) - 1U, &out_len), -ENOBUFS);
}

ZTEST_SUITE(crypto, NULL, NULL, NULL, NULL, NULL);
