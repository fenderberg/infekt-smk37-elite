/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 J0KERPACK */
#ifndef SY_HYB_LFOW_H
#define SY_HYB_LFOW_H
#include <stdint.h>
#ifdef HYB_LFOW_PACK
extern const uint8_t sy_hyb_lfow_p[];   /* (make_engine.py 4d: 11 bits a point) */
static inline __attribute__((always_inline)) int sy_lfow_at(int wv, int j)   /* wave wv's point j (x 1000) */
{
    const unsigned o = (unsigned)(wv * 64 + j) * 11u;
    const uint8_t *b = sy_hyb_lfow_p + (o >> 3);
    const int v = (int)(((unsigned)b[0] | (unsigned)b[1] << 8 | (unsigned)b[2] << 16) >> (o & 7u) & 0x7ffu);
    return (v ^ 0x400) - 0x400;
}
#else
extern const int16_t sy_hyb_lfow[62][64];   /* (Bluetooth build: x 1000) */
#endif
#endif
