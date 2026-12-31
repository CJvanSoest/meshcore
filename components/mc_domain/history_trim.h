// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT
//
// Pure trim math for the on-disk chat log (history.c). Kept
// free of ESP-IDF / mbedtls / FreeRTOS so it can be unit-tested on the host
// (tests/test_history_trim.c) — the file walk and rewrite stay in history.c.

#pragma once

#include <stdint.h>

// Given a file's record sizes in stored order (oldest first) and a byte cap,
// return the index of the first record to KEEP so the retained tail (the
// newest records) fits within `cap`. Records before the returned index are
// dropped. Returns 0 when everything already fits. Always keeps at least the
// single newest record, even if it alone exceeds the cap.
int history_trim_first_kept(const uint32_t* sizes, int count, uint32_t cap);
