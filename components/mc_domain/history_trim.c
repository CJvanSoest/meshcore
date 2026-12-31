// SPDX-FileCopyrightText: 2026 CJ van Soest
// SPDX-License-Identifier: MIT

#include "history_trim.h"

int history_trim_first_kept(const uint32_t* sizes, int count, uint32_t cap) {
    if (count <= 0) return 0;
    uint32_t acc  = 0;
    int      kept = 0;
    // Grow the kept tail from the newest record backwards until the next
    // (older) record would overflow the cap.
    for (int i = count - 1; i >= 0; i--) {
        uint32_t next = acc + sizes[i];
        if (next > cap && kept > 0) break;
        acc = next;
        kept++;
    }
    if (kept == 0) kept = 1;  // always keep the newest record
    return count - kept;
}
