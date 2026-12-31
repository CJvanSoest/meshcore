// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT
//
// Host test for the chat-log record formats: MCR1 stays readable, MCR2
// round-trips and rejects tampering, and both can be walked in one log.

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mc_aes.h"
#include "mc_record.h"

#define MAX_TEXT 160

static size_t make_v1(const uint8_t* key, const char* s, uint8_t* out) {
    uint16_t n      = (uint16_t)strlen(s);
    size_t   padded = mc_record_body_size(1, n);
    uint8_t  pt[MAX_TEXT + 32];
    memset(out, 0, MC_RECORD_HDR_LEN);
    memcpy(out, "MCR1", 4);
    out[4] = (uint8_t)n;
    memset(out + 12, 0x33, 16);
    memcpy(pt, s, n);
    memset(pt + n, (int)(padded - n), padded - n);
    mc_aes_t aes;
    mc_aes128_init(&aes, key);
    mc_aes128_cbc_encrypt(&aes, out + 12, padded, pt, out + MC_RECORD_HDR_LEN);
    return MC_RECORD_HDR_LEN + padded;
}

int main(void) {
    uint8_t legacy[32], key[32], other[32], iv[16];
    memset(legacy, 1, 32);
    memset(key, 2, 32);
    memset(other, 3, 32);
    memset(iv, 4, 16);

    uint8_t  log[1024], text[MC_RECORD_MAX_BODY(MAX_TEXT)];
    uint16_t len = 0;
    size_t   a   = make_v1(legacy, "old message", log);
    size_t   b   = mc_record_seal(key, iv, 1234, 1, (const uint8_t*)"new message", 11, log + a, sizeof(log) - a);
    assert(b == MC_RECORD_HDR_LEN + 11 + 16);
    assert(mc_record_seal(key, iv, 1234, 1, (const uint8_t*)"new message", 11, log + a, b - 1) == 0);

    // Walk the mixed log the way history.c does.
    const char* want[] = {"old message", "new message"};
    size_t      off    = 0;
    for (int i = 0; i < 2; i++) {
        int v = mc_record_parse_header(log + off, MAX_TEXT, &len);
        assert(v == i + 1 && len == 11);
        assert(mc_record_open(legacy, key, log + off, log + off + MC_RECORD_HDR_LEN, text));
        assert(memcmp(text, want[i], 11) == 0);
        off += MC_RECORD_HDR_LEN + mc_record_body_size(v, len);
    }
    assert(off == a + b);

    uint8_t* r = log + a;
    assert(!mc_record_open(legacy, other, r, r + MC_RECORD_HDR_LEN, text));
    assert(!mc_record_open(legacy, NULL, r, r + MC_RECORD_HDR_LEN, text));
    for (size_t i = 0; i < b; i++) {
        r[i] ^= 1;
        // A damaged length would change how much is read, so only check records
        // that still parse to the same size.
        if (i != 4 && i != 5) assert(!mc_record_open(legacy, key, r, r + MC_RECORD_HDR_LEN, text));
        r[i] ^= 1;
    }
    log[4] = 0;
    assert(mc_record_parse_header(log, MAX_TEXT, &len) == 0);

    puts("test_mc_record: OK");
    return 0;
}
