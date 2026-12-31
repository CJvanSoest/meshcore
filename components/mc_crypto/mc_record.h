// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT
//
// One record of the on-disk chat log. Both formats share a 28-byte header:
//   magic[4], u16 plain_len, u8 flags, u8 reserved, u32 ts_unix, u8 iv[16]
// "MCR1": AES-128-CBC with PKCS#7, key derived from the identity (read only).
// "MCR2": AES-256-GCM with a random key; iv[0..11] is the nonce, the header is
//         authenticated and a 16-byte tag follows the ciphertext.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MC_RECORD_HDR_LEN     28
#define MC_RECORD_KEY_LEN     32
// Largest body for n bytes of text, either format.
#define MC_RECORD_MAX_BODY(n) ((n) + 32)

// Returns the format version (1 or 2) and the text length, or 0 if the header
// is not a record or the length is outside 1..max_text.
int mc_record_parse_header(const uint8_t hdr[MC_RECORD_HDR_LEN], uint16_t max_text, uint16_t* plain_len);

size_t mc_record_body_size(int version, uint16_t plain_len);

// Write an MCR2 record. The first 12 bytes of iv must be fresh random for every
// call. Returns the record length, or 0 on failure.
size_t mc_record_seal(const uint8_t key[MC_RECORD_KEY_LEN], const uint8_t iv[16], uint32_t ts_unix, uint8_t flags,
                      const uint8_t* text, uint16_t len, uint8_t* out, size_t cap);

// Decrypt a record with the key that belongs to its format. `text` needs room
// for MC_RECORD_MAX_BODY(plain_len). False on a wrong or missing key, or damage.
bool mc_record_open(const uint8_t legacy_key[MC_RECORD_KEY_LEN], const uint8_t key[MC_RECORD_KEY_LEN],
                    const uint8_t hdr[MC_RECORD_HDR_LEN], const uint8_t* body, uint8_t* text);
