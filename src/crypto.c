/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "crypto.h"
/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define CRYPTO_PRIV_KEY_ID  ((psa_key_id_t)0x00010001)

struct current_operation
{
    psa_hash_operation_t op;
    uint8_t hash[SHA256_LEN];
    size_t hash_len;
};
/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */

static K_MUTEX_DEFINE(sha256_lock);
static struct current_operation cop = {0};
static psa_key_id_t aes_key = PSA_KEY_ID_NULL;
static const uint8_t kdf_info[] = "ESWDP-v1 ECIES P-256 HKDF-SHA256 AES-256-GCM";

LOG_MODULE_REGISTER(crypto, LOG_LEVEL_DBG);
/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */
int crypto_provision_key(void)
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t id;
    psa_status_t status;

    psa_set_key_type(&attr, CRYPTO_KEY_TYPE);
    psa_set_key_bits(&attr, CRYPTO_KEY_BITS);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDH);
    psa_set_key_lifetime(&attr, PSA_KEY_LIFETIME_PERSISTENT);
    psa_set_key_id(&attr, CRYPTO_PRIV_KEY_ID);

    status = psa_generate_key(&attr, &id);
    psa_reset_key_attributes(&attr);

    if (status == PSA_SUCCESS) {
        LOG_INF("Private key generated");
    }
    else if (status == PSA_ERROR_ALREADY_EXISTS) {
        LOG_WRN("Private key already exists");
    }
    else {
        __ASSERT(0, "Failure during private key generation %d", status);
    }
    return 0;
}

static int psa_to_errno(psa_status_t status)
{
    switch (status) {
    case PSA_SUCCESS:                 return 0;
    case PSA_ERROR_INVALID_SIGNATURE: return -EBADMSG;
    case PSA_ERROR_INVALID_ARGUMENT:  return -EINVAL;
    case PSA_ERROR_BUFFER_TOO_SMALL:  return -ENOBUFS;
    case PSA_ERROR_NOT_SUPPORTED:     return -ENOTSUP;
    default:                          return -EIO;
    }
}

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int crypto_get_sha256(const uint8_t *data, size_t len, uint8_t hash[SHA256_LEN])
{
    psa_status_t status;
    size_t hash_len;

    if ((data == NULL && len != 0) || hash == NULL) {
        return -EINVAL;
    }

    status = psa_crypto_init();
    if (status != PSA_SUCCESS) {
        LOG_ERR("psa_crypto_init: %d", status);
        return -EIO;
    }

    status = psa_hash_compute(PSA_ALG_SHA_256, data, len, hash, SHA256_LEN, &hash_len);
    if (status != PSA_SUCCESS || hash_len != SHA256_LEN) {
        LOG_ERR("psa_hash_compute: %d", status);
        return -EIO;
    }
    LOG_HEXDUMP_DBG(hash, hash_len, "Hash");

    return 0;
}

int crypto_sha256_start(k_timeout_t timeout)
{
    if (k_mutex_lock(&sha256_lock, timeout) != 0) {
        return -EBUSY;
    }
    cop.op = psa_hash_operation_init();
    if (psa_hash_setup(&cop.op, PSA_ALG_SHA_256) != PSA_SUCCESS) {
        LOG_ERR("psa_hash_operation_init failure");
        k_mutex_unlock(&sha256_lock);
        return -EIO;
    }
    return 0;
}

int crypto_sha256_update(const uint8_t *data, size_t len)
{
    if (psa_hash_update(&cop.op, data, len) != PSA_SUCCESS) {
        LOG_ERR("psa_hash_update failure");
        psa_hash_abort(&cop.op);
        k_mutex_unlock(&sha256_lock);
        return -EIO;
    }
    return 0;
}

int crypto_sha256_done(uint8_t hash[SHA256_LEN])
{
    int err = 0;
    size_t hash_len = 0;
    if (psa_hash_finish(&cop.op, hash, SHA256_LEN, &hash_len) != PSA_SUCCESS) {
        LOG_ERR("psa_hash_finish failure");
        psa_hash_abort(&cop.op);
        err =  -EIO;
    }
    if (!err)
        LOG_HEXDUMP_DBG(hash, hash_len, "Hash");
    k_mutex_unlock(&sha256_lock);
    return err;
}

int crypto_get_public_key(uint8_t *pub, size_t pub_size, size_t *pub_len)
{
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_status_t status;
    int ret = 0;

    if (pub == NULL || pub_len == NULL) {
        return -EINVAL;
    }
    if (pub_size < CRYPTO_PUBKEY_LEN) {
        return -ENOBUFS;
    }

    status = psa_crypto_init();
    if (status != PSA_SUCCESS) {
        return -EIO;
    }

    status = psa_get_key_attributes(CRYPTO_PRIV_KEY_ID, &attr);
    if (status == PSA_ERROR_INVALID_HANDLE || status == PSA_ERROR_DOES_NOT_EXIST) {
        return -ENOENT;
    }
    if (status != PSA_SUCCESS) {
        LOG_ERR("psa_get_key_attributes: %d", status);
        return -EIO;
    }

    if (psa_get_key_type(&attr) != CRYPTO_KEY_TYPE ||
        psa_get_key_bits(&attr) != CRYPTO_KEY_BITS ||
        psa_get_key_algorithm(&attr) != PSA_ALG_ECDH ||
        (psa_get_key_usage_flags(&attr) & PSA_KEY_USAGE_DERIVE) == 0) {
        LOG_ERR("Unexpected key in Flash");
        ret = -EINVAL;
        goto out;
    }

    status = psa_export_public_key(CRYPTO_PRIV_KEY_ID, pub, pub_size, pub_len);
    if (status != PSA_SUCCESS) {
        LOG_ERR("psa_export_public_key: %d", status);
        ret = -EIO;
    }

out:
    psa_reset_key_attributes(&attr);
    return ret;
}

int crypto_derive_aes_key(const uint8_t eph_pub[CRYPTO_PUBKEY_LEN])
{
    psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    uint8_t salt[2 * CRYPTO_PUBKEY_LEN];
    size_t dev_pub_len;
    psa_status_t status;
    int err;

    if (aes_key != PSA_KEY_ID_NULL)
    {
        return -EALREADY;
    }

    memcpy(salt, eph_pub, CRYPTO_PUBKEY_LEN);
    err = crypto_get_public_key(&salt[CRYPTO_PUBKEY_LEN], CRYPTO_PUBKEY_LEN, &dev_pub_len);
    if (err) {
        return err;
    }

    /* SALT -> SECRET -> INFO */
    status = psa_key_derivation_setup(&op,
        PSA_ALG_KEY_AGREEMENT(PSA_ALG_ECDH, PSA_ALG_HKDF(PSA_ALG_SHA_256)));
    if (status != PSA_SUCCESS) {
        goto out;
    }

    status = psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT,
                        salt, sizeof(salt));
    if (status != PSA_SUCCESS) {
        goto out;
    }

    status = psa_key_derivation_key_agreement(&op, PSA_KEY_DERIVATION_INPUT_SECRET,
                          CRYPTO_PRIV_KEY_ID,
                          eph_pub, CRYPTO_PUBKEY_LEN);
    if (status != PSA_SUCCESS) {
        goto out;
    }

    status = psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_INFO,
                        kdf_info, sizeof(kdf_info) - 1); /* remove '\0' */
    if (status != PSA_SUCCESS) {
        goto out;
    }

    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attr, PSA_ALG_GCM);

    status = psa_key_derivation_output_key(&attr, &op, &aes_key);

out:
    psa_key_derivation_abort(&op);
    psa_reset_key_attributes(&attr);
    if (status != PSA_SUCCESS) {
        LOG_ERR("derive_aes_key: %d", status);
    }
    return psa_to_errno(status);
}

int crypto_destroy_aes_key(void)
{
    int err = psa_to_errno(psa_destroy_key(aes_key));
    aes_key = PSA_KEY_ID_NULL;
    return err;
}

int crypto_decrypt(const uint8_t nonce[CRYPTO_NONCE_LEN],
           const uint8_t *aad, size_t aad_len,
           const uint8_t *ct, size_t ct_len,
           uint8_t *out, size_t out_size, size_t *out_len)
{
    
    psa_status_t status;
    int err;

    if (aes_key == PSA_KEY_ID_NULL) {
        return -EAGAIN;
    }
    if (!nonce || !ct || !out || !out_len ||
        (!aad && aad_len != 0) || ct_len < CRYPTO_TAG_LEN) {
        return -EINVAL;
    }
    if (out_size < ct_len - CRYPTO_TAG_LEN) {
        return -ENOBUFS;
    }

    status = psa_aead_decrypt(aes_key, PSA_ALG_GCM,
                  nonce, CRYPTO_NONCE_LEN,
                  aad, aad_len,
                  ct, ct_len,
                  out, out_size, out_len);

    if (status != PSA_SUCCESS) {
        memset(out, 0, out_size);
        *out_len = 0;
        LOG_WRN("psa_aead_decrypt: %d", status);
    }
    return psa_to_errno(status);
}
/* ============================================================================================== */
