/* SPDX-License-Identifier: GPL-3.0-only */
/* SMK-37 Elite, USB build. Each platform object owns two 4 KiB sectors.
 * The bank A journal and pad objects keep their original addresses.
 * User banks C and D share a second journal with its own spare sector. */
#pragma once
enum {
    OBJ_SETTINGS, OBJ_PANEL, OBJ_SEQ, OBJ_DRUM, OBJ_SEQX,
    OBJ_DRUMX = OBJ_SEQX + 2, OBJ_LSET = OBJ_DRUMX + 3,
    OBJ_PAD = OBJ_LSET + 1, OBJ_NOBJ = OBJ_PAD + 3
};
#define APP_STORE_MAP {0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, 0xA5000u, \
                       0xA7000u, 0xA9000u, 0xAB000u, 0xAD000u, 0xAF000u, \
                       0xE4000u, 0xE6000u, 0xE8000u}
#define BK_LO 0xB1000u
#define BK_HI 0xBB000u
#define BK_EXT_LO 0xC2000u
#define BK_EXT_HI 0xD5000u
#define BK_FIRST_NLOG 9u
#define BK_NOLD 0u
#define BK_OBJ0 0u
#define UB_BANKS 3u
_Static_assert(0x9D000u + OBJ_PAD * 8192u == BK_LO, "Elite object pairs before the user bank");
_Static_assert(BK_HI - BK_LO == 10u * 4096u, "Elite bank and spare");
_Static_assert(BK_EXT_HI - BK_EXT_LO == 19u * 4096u && BK_EXT_HI <= 0xE4000u, "Elite C/D banks and spare");
