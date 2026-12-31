// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT
//
// Host test for the sealed backup envelope: PBKDF2 vectors, round-trip, wrong
// passphrase, and tamper/truncation rejection.

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mc_seal.h"

static void check_pbkdf2(uint32_t iter, const char* hex) {
    uint8_t out[32];
    char    got[65];
    assert(mc_pbkdf2_sha256((const uint8_t*)"password", 8, (const uint8_t*)"salt", 4, iter, out));
    for (int i = 0; i < 32; i++) snprintf(got + 2 * i, 3, "%02x", out[i]);
    assert(strcmp(got, hex) == 0);
}

int main(void) {
    // Published PBKDF2-HMAC-SHA256 vectors (password / salt).
    check_pbkdf2(1, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    check_pbkdf2(2, "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    check_pbkdf2(4096, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");

    uint8_t salt[16], nonce[12], key[32], wrong[32];
    memset(salt, 0x11, sizeof(salt));
    memset(nonce, 0x22, sizeof(nonce));
    assert(mc_pbkdf2_sha256((const uint8_t*)"correct horse battery", 21, salt, 16, 10, key));
    assert(mc_pbkdf2_sha256((const uint8_t*)"correct horse batterz", 21, salt, 16, 10, wrong));

    const uint8_t plain[] = "identity seed and channel secrets";
    uint8_t       env[sizeof(plain) + MC_SEAL_OVERHEAD], out[sizeof(plain)];
    size_t        n = mc_seal(key, 10, salt, nonce, plain, sizeof(plain), env, sizeof(env));
    assert(n == sizeof(env));
    assert(mc_seal(key, 10, salt, nonce, plain, sizeof(plain), env, sizeof(env) - 1) == 0);
    for (size_t i = 0; i + sizeof(plain) <= n; i++) assert(memcmp(env + i, plain, sizeof(plain)) != 0);

    uint32_t it = 0;
    uint8_t  got_salt[16];
    assert(mc_seal_read_header(env, n, &it, got_salt) && it == 10 && memcmp(got_salt, salt, 16) == 0);

    size_t m = 0;
    assert(mc_unseal(key, env, n, out, sizeof(out), &m) && m == sizeof(plain) && memcmp(out, plain, m) == 0);
    assert(!mc_unseal(wrong, env, n, out, sizeof(out), &m));
    assert(!mc_unseal(key, env, n - 1, out, sizeof(out), &m));
    for (size_t i = 0; i < n; i++) {  // every byte, header included
        env[i] ^= 1;
        assert(!mc_unseal(key, env, n, out, sizeof(out), &m));
        env[i] ^= 1;
    }

    env[11] = 0xFF;  // absurd iteration count must be refused before deriving
    assert(!mc_seal_read_header(env, n, &it, got_salt));

    puts("test_mc_seal: OK");
    return 0;
}
