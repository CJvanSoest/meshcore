// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT
//
// Passphrase-sealed envelope for data at rest (the SD config backup).
// AES-256-GCM with a PBKDF2-HMAC-SHA256 key, on the PSA API only so it links
// into the host tests. Not used on the air.
//
// Layout (little-endian):
//   0  magic[4] = "MCBE"
//   4  u16 version = 1
//   6  u16 reserved = 0
//   8  u32 PBKDF2 iterations
//   12 u8  salt[16]
//   28 u8  nonce[12]
//   40 ciphertext, then u8 tag[16]
// The 40-byte header is authenticated as additional data.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MC_SEAL_KEY_LEN   32
#define MC_SEAL_SALT_LEN  16
#define MC_SEAL_NONCE_LEN 12
#define MC_SEAL_HDR_LEN   40
#define MC_SEAL_TAG_LEN   16
#define MC_SEAL_OVERHEAD  (MC_SEAL_HDR_LEN + MC_SEAL_TAG_LEN)
// Upper bound accepted from a file, so a damaged header cannot hang the device.
#define MC_SEAL_MAX_ITER  2000000u

bool mc_pbkdf2_sha256(const uint8_t* pass, size_t pass_len, const uint8_t* salt, size_t salt_len, uint32_t iterations,
                      uint8_t out[MC_SEAL_KEY_LEN]);

// True if buf starts like a sealed envelope; fills iterations and salt, which
// the caller needs to derive the key.
bool mc_seal_read_header(const uint8_t* buf, size_t len, uint32_t* iterations, uint8_t salt[MC_SEAL_SALT_LEN]);

// Returns the envelope length, or 0 on failure. The nonce must be fresh random
// for every call with the same key.
size_t mc_seal(const uint8_t key[MC_SEAL_KEY_LEN], uint32_t iterations, const uint8_t salt[MC_SEAL_SALT_LEN],
               const uint8_t nonce[MC_SEAL_NONCE_LEN], const uint8_t* plain, size_t plain_len, uint8_t* out,
               size_t cap);

// Returns false on a wrong key or any modification of header or body.
bool mc_unseal(const uint8_t key[MC_SEAL_KEY_LEN], const uint8_t* buf, size_t len, uint8_t* out, size_t cap,
               size_t* out_len);
