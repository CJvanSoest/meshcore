// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT

#include "mc_seal.h"
#include <string.h>
#include "psa/crypto.h"

static const uint8_t MAGIC[4] = {'M', 'C', 'B', 'E'};

// HMAC state after absorbing one pad block. PBKDF2 clones it for every round
// instead of re-hashing the key, which halves the work per iteration.
static bool pad_state(psa_hash_operation_t* op, const uint8_t k0[64], uint8_t pad) {
    uint8_t block[64];
    for (int i = 0; i < 64; i++) block[i] = k0[i] ^ pad;
    return psa_hash_setup(op, PSA_ALG_SHA_256) == PSA_SUCCESS && psa_hash_update(op, block, 64) == PSA_SUCCESS;
}

static bool hash_from(const psa_hash_operation_t* base, const uint8_t* msg, size_t len, uint8_t out[32]) {
    psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
    size_t               n  = 0;
    bool ok = psa_hash_clone(base, &op) == PSA_SUCCESS && psa_hash_update(&op, msg, len) == PSA_SUCCESS &&
              psa_hash_finish(&op, out, 32, &n) == PSA_SUCCESS;
    psa_hash_abort(&op);
    return ok;
}

bool mc_pbkdf2_sha256(const uint8_t* pass, size_t pass_len, const uint8_t* salt, size_t salt_len, uint32_t iterations,
                      uint8_t out[MC_SEAL_KEY_LEN]) {
    if (!iterations || salt_len > 60 || psa_crypto_init() != PSA_SUCCESS) return false;

    uint8_t k0[64] = {0};
    size_t  n      = 0;
    if (pass_len > 64) {
        if (psa_hash_compute(PSA_ALG_SHA_256, pass, pass_len, k0, 32, &n) != PSA_SUCCESS) return false;
    } else {
        memcpy(k0, pass, pass_len);
    }

    psa_hash_operation_t inner = PSA_HASH_OPERATION_INIT;
    psa_hash_operation_t outer = PSA_HASH_OPERATION_INIT;
    bool                 ok    = pad_state(&inner, k0, 0x36) && pad_state(&outer, k0, 0x5c);

    // One output block only: the key is exactly one SHA-256 digest long.
    uint8_t msg[64], u[32], mid[32];
    memcpy(msg, salt, salt_len);
    memcpy(msg + salt_len, "\0\0\0\1", 4);
    ok = ok && hash_from(&inner, msg, salt_len + 4, mid) && hash_from(&outer, mid, 32, u);
    memcpy(out, u, 32);
    for (uint32_t i = 1; ok && i < iterations; i++) {
        ok = hash_from(&inner, u, 32, mid) && hash_from(&outer, mid, 32, u);
        for (int b = 0; b < 32; b++) out[b] ^= u[b];
    }

    psa_hash_abort(&inner);
    psa_hash_abort(&outer);
    memset(k0, 0, sizeof(k0));
    return ok;
}

static bool import_key(const uint8_t key[MC_SEAL_KEY_LEN], psa_key_usage_t usage, psa_key_id_t* id) {
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, usage);
    psa_set_key_algorithm(&attr, PSA_ALG_GCM);
    return psa_import_key(&attr, key, MC_SEAL_KEY_LEN, id) == PSA_SUCCESS;
}

bool mc_seal_read_header(const uint8_t* buf, size_t len, uint32_t* iterations, uint8_t salt[MC_SEAL_SALT_LEN]) {
    if (!buf || len < MC_SEAL_OVERHEAD || memcmp(buf, MAGIC, 4) != 0) return false;
    if (buf[4] != 1 || buf[5] != 0) return false;
    uint32_t it = (uint32_t)buf[8] | ((uint32_t)buf[9] << 8) | ((uint32_t)buf[10] << 16) | ((uint32_t)buf[11] << 24);
    if (it == 0 || it > MC_SEAL_MAX_ITER) return false;
    if (iterations) *iterations = it;
    if (salt) memcpy(salt, buf + 12, MC_SEAL_SALT_LEN);
    return true;
}

size_t mc_seal(const uint8_t key[MC_SEAL_KEY_LEN], uint32_t iterations, const uint8_t salt[MC_SEAL_SALT_LEN],
               const uint8_t nonce[MC_SEAL_NONCE_LEN], const uint8_t* plain, size_t plain_len, uint8_t* out,
               size_t cap) {
    if (cap < plain_len + MC_SEAL_OVERHEAD) return 0;
    memcpy(out, MAGIC, 4);
    out[4] = 1;
    out[5] = out[6] = out[7] = 0;
    for (int i = 0; i < 4; i++) out[8 + i] = (uint8_t)(iterations >> (8 * i));
    memcpy(out + 12, salt, MC_SEAL_SALT_LEN);
    memcpy(out + 28, nonce, MC_SEAL_NONCE_LEN);

    psa_key_id_t id;
    if (!import_key(key, PSA_KEY_USAGE_ENCRYPT, &id)) return 0;
    size_t n  = 0;
    bool   ok = psa_aead_encrypt(id, PSA_ALG_GCM, nonce, MC_SEAL_NONCE_LEN, out, MC_SEAL_HDR_LEN, plain, plain_len,
                                 out + MC_SEAL_HDR_LEN, cap - MC_SEAL_HDR_LEN, &n) == PSA_SUCCESS;
    psa_destroy_key(id);
    return ok ? MC_SEAL_HDR_LEN + n : 0;
}

bool mc_unseal(const uint8_t key[MC_SEAL_KEY_LEN], const uint8_t* buf, size_t len, uint8_t* out, size_t cap,
               size_t* out_len) {
    if (!mc_seal_read_header(buf, len, NULL, NULL) || cap < len - MC_SEAL_OVERHEAD) return false;
    psa_key_id_t id;
    if (!import_key(key, PSA_KEY_USAGE_DECRYPT, &id)) return false;
    size_t n  = 0;
    bool   ok = psa_aead_decrypt(id, PSA_ALG_GCM, buf + 28, MC_SEAL_NONCE_LEN, buf, MC_SEAL_HDR_LEN,
                                 buf + MC_SEAL_HDR_LEN, len - MC_SEAL_HDR_LEN, out, cap, &n) == PSA_SUCCESS;
    psa_destroy_key(id);
    if (ok && out_len) *out_len = n;
    return ok;
}
