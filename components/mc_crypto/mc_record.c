// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT

#include "mc_record.h"
#include <string.h>
#include "mc_aes.h"
#include "psa/crypto.h"

#define TAG_LEN   16
#define NONCE_LEN 12

int mc_record_parse_header(const uint8_t hdr[MC_RECORD_HDR_LEN], uint16_t max_text, uint16_t* plain_len) {
    if (memcmp(hdr, "MCR", 3) != 0 || (hdr[3] != '1' && hdr[3] != '2')) return 0;
    uint16_t n = (uint16_t)(hdr[4] | (hdr[5] << 8));
    if (n == 0 || n > max_text) return 0;
    if (plain_len) *plain_len = n;
    return hdr[3] - '0';
}

size_t mc_record_body_size(int version, uint16_t plain_len) {
    if (version == 2) return (size_t)plain_len + TAG_LEN;
    return ((size_t)plain_len + 16) / 16 * 16;  // PKCS#7 always adds 1..16
}

static bool import_key(const uint8_t key[MC_RECORD_KEY_LEN], psa_key_usage_t usage, psa_key_id_t* id) {
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, usage);
    psa_set_key_algorithm(&attr, PSA_ALG_GCM);
    return psa_import_key(&attr, key, MC_RECORD_KEY_LEN, id) == PSA_SUCCESS;
}

size_t mc_record_seal(const uint8_t key[MC_RECORD_KEY_LEN], const uint8_t iv[16], uint32_t ts_unix, uint8_t flags,
                      const uint8_t* text, uint16_t len, uint8_t* out, size_t cap) {
    size_t total = MC_RECORD_HDR_LEN + mc_record_body_size(2, len);
    if (!len || cap < total) return 0;
    memcpy(out, "MCR2", 4);
    out[4] = (uint8_t)len;
    out[5] = (uint8_t)(len >> 8);
    out[6] = flags;
    out[7] = 0;
    for (int i = 0; i < 4; i++) out[8 + i] = (uint8_t)(ts_unix >> (8 * i));
    memcpy(out + 12, iv, 16);

    psa_key_id_t id;
    if (!import_key(key, PSA_KEY_USAGE_ENCRYPT, &id)) return 0;
    size_t n  = 0;
    bool   ok = psa_aead_encrypt(id, PSA_ALG_GCM, iv, NONCE_LEN, out, MC_RECORD_HDR_LEN, text, len,
                                 out + MC_RECORD_HDR_LEN, cap - MC_RECORD_HDR_LEN, &n) == PSA_SUCCESS;
    psa_destroy_key(id);
    return ok ? total : 0;
}

bool mc_record_open(const uint8_t legacy_key[MC_RECORD_KEY_LEN], const uint8_t key[MC_RECORD_KEY_LEN],
                    const uint8_t hdr[MC_RECORD_HDR_LEN], const uint8_t* body, uint8_t* text) {
    uint16_t len     = 0;
    int      version = mc_record_parse_header(hdr, UINT16_MAX, &len);
    size_t   size    = mc_record_body_size(version, len);

    if (version == 1 && legacy_key) {
        mc_aes_t aes;
        mc_aes128_init(&aes, legacy_key);
        mc_aes128_cbc_decrypt(&aes, hdr + 12, size, body, text);
        uint8_t pad = text[size - 1];
        return pad >= 1 && pad <= 16 && size - pad == len;
    }
    if (version == 2 && key) {
        psa_key_id_t id;
        if (!import_key(key, PSA_KEY_USAGE_DECRYPT, &id)) return false;
        size_t n = 0;
        bool ok  = psa_aead_decrypt(id, PSA_ALG_GCM, hdr + 12, NONCE_LEN, hdr, MC_RECORD_HDR_LEN, body, size, text, len,
                                    &n) == PSA_SUCCESS;
        psa_destroy_key(id);
        return ok && n == len;
    }
    return false;
}
