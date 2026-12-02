/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "elite_storage.h"

static uint8_t flash[1u << 20], before[sizeof flash];
static int inside(uint32_t a, uint32_t n, uint32_t lo, uint32_t hi)
{
    return a >= lo && a < hi && n <= hi - a;
}
static int read_range(uint32_t a, void *dst, uint32_t n, uint32_t lo, uint32_t hi)
{
    assert(inside(a, n, lo, hi));
    memcpy(dst, flash + a, n);
    return 0;
}
static int erase(uint32_t a, uint32_t lo, uint32_t hi)
{
    assert(!(a % 4096u) && inside(a, 4096u, lo, hi));
    memset(flash + a, 0xff, 4096u);
    return 0;
}
static int program(uint32_t a, const void *src, uint32_t n, uint32_t lo, uint32_t hi)
{
    assert(inside(a, n, lo, hi) && (a % 256u) + n <= 256u);
    for (unsigned i = 0; i < n; ++i) {
        uint8_t v = ((const uint8_t *)src)[i];
        assert((flash[a+i] & v) == v);
        flash[a+i] = v;
    }
    return 0;
}
static int st_read(uint32_t a, void *dst, uint32_t n)
{
    return a < BK_LO ? read_range(a, dst, n, 0x9D000u, BK_LO) : read_range(a, dst, n, 0xE4000u, 0xEA000u);
}
static int st_erase(uint32_t a)
{
    return a < BK_LO ? erase(a, 0x9D000u, BK_LO) : erase(a, 0xE4000u, 0xEA000u);
}
static int st_prog(uint32_t a, const void *p, uint32_t n)
{
    return a < BK_LO ? program(a, p, n, 0x9D000u, BK_LO) : program(a, p, n, 0xE4000u, 0xEA000u);
}
#include "storage.c"
static int plat_data_read(uint32_t a, void *p, uint32_t n)
{
    return a < BK_HI ? read_range(a, p, n, BK_LO, BK_HI) : read_range(a, p, n, BK_EXT_LO, BK_EXT_HI);
}
static int plat_data_write(uint32_t a, const void *p, uint32_t n)
{
    return a < BK_HI ? program(a, p, n, BK_LO, BK_HI) : program(a, p, n, BK_EXT_LO, BK_EXT_HI);
}
static int plat_data_erase(uint32_t a)
{
    return a < BK_HI ? erase(a, BK_LO, BK_HI) : erase(a, BK_EXT_LO, BK_EXT_HI);
}
#define PLAT_POOL
#define FM1_BOARD_SMK37 1
#include "elite_factory.inc"
#define BK_DEFAULT_BYTE(l, off) ((l) < BK_FIRST_NLOG ? elite_factory[(l) * 3840u + (off)] : 0u)
#define BK_NLOG (9u * UB_BANKS)
#include "bankstore.c"
#define UB_PER 15u
#define UB_OBJS 9u
#define UB_SLOTS 128u
#define UB_N (UB_BANKS * UB_SLOTS)
static const uint8_t INIT_PATCH[256];
#include "scan.inc"

#define FV_N 16u
#define PU_0 256u
#define PB_0 128u
#define PATCH_INIT (PU_0 + UB_N)
#define PATCH_N (PATCH_INIT + 1u)
#include "patch_ids.inc"
#define UI_LATE
#define store_write st_save_part
#define plat_store_read st_load_part
static struct { uint8_t n; uint16_t p[FV_N]; } fv;
#include "favorites.inc"

#define SH_LEN 265u
#define SQ_XPER 16u
#define SQ_XREC 196u
#define PLAT_STORE_MAX ST_PAYLOAD_MAX
#define SY_M_N 4u
#define SY_MAX_VOICES 16u
#define MX_SEND_PATCH 128u
#define MX_UNX_L 7u
#define LAT_HIGH 3u
#define PV_CC_OFF 121u
#define MO_B 31u
#include "elite_pad_store.h"
static unsigned tick, saves, recalls;
static uint32_t plat_ms(void) { return tick; }
static void elite_pad_save(unsigned p) { assert(p == 2); ++saves; }
static void elite_pad_recall(unsigned p) { assert(p == 2); ++recalls; }
#include "pad_gesture.inc"

static void test_pad_gesture(void)
{
    elite_patch_pads(4, 4, 1);
    tick = 999;
    elite_patch_pads(0, 0, 1);
    assert(recalls == 1 && !saves);
    elite_patch_pads(4, 4, 1);
    tick += 1000;
    elite_patch_pads(0, 4, 1);
    elite_patch_pads(0, 4, 1);
    elite_patch_pads(0, 0, 1);
    assert(saves == 1 && recalls == 1);
    elite_patch_pads(4, 4, 1);
    elite_patch_pads(0, 4, 0);
    tick += 1500;
    elite_patch_pads(0, 0, 1);
    assert(saves == 1 && recalls == 1);
}
static void test_pad_copies(void)
{
    elite_pad_record r = { .voices_a = 6, .max_voices = 16, .routing = 1, .tempo = 60 };
    /* Each pad contains two complete buffers, independent of the banks. */
    for (unsigned p = 0; p < 16; ++p) {
        assert(!elite_pad_read(p, &elite_pad_buf));
        r.part[0].origin_lo = 7; r.part[0].origin_hi = 2;  /* D008 */
        r.part[1].origin_lo = 128; r.part[1].origin_hi = 1; /* C001 */
        memset(r.part[0].data, p + 1, SH_LEN);
        memset(r.part[1].data, p + 31, SH_LEN);
        assert(!elite_pad_write(p, &r));
    }
    r.tag[2] = 2; r.tag[3] = 2;  /* an older pad uses 384 for INIT */
    r.part[0].origin_lo = 0; r.part[0].origin_hi = 1;
    memset(r.part[0].data, 99, SH_LEN);
    memset(r.part[1].data, 123, SH_LEN);
    assert(!st_save_part(OBJ_PAD, 2 * EL_PAD_V2_STRIDE, &r, sizeof r));
    elite_pad_v1 old = { {'P', 'D', 1, 15}, 128, 1, {7} };
    assert(!st_save_part(OBJ_SEQX + 1, EL_SEQ_START + EL_PAD_STRIDE, &old, sizeof old));
    memset(&old, 0, sizeof old);
    assert(elite_pad_read_v1(15, &old) && old.data[0] == 7);
    assert(elite_old_patch(old.origin_lo | (unsigned)old.origin_hi << 8) == PATCH_INIT);
    /* Updating the panel or the last sequencer record must keep all pad copies. */
    assert(!st_save_part(OBJ_PANEL, 4, r.part[0].data, 32));
    for (unsigned i = 0; i < 2; ++i)
        assert(!st_save_part(OBJ_SEQX + i, EL_SEQ_START - 1u, r.part[0].data, 1));
    for (unsigned p = 0; p < 16; ++p) {
        assert(elite_pad_read(p, &r));
        assert(elite_pad_origin(&r, 0) == PU_0 + (p == 2 ? 0u : 263u));
        assert(elite_pad_origin(&r, 1) == (p == 2 ? PATCH_INIT : PU_0 + UB_SLOTS));
        for (unsigned i = 0; i < SH_LEN; ++i) {
            assert(r.part[0].data[i] == (p == 2 ? 99 : p + 1));
            assert(r.part[1].data[i] == (p == 2 ? 123 : p + 31));
        }
    }
}

static void test_extra_banks(void)
{
    static uint8_t bank_a[BK_HI - BK_LO], pad_store[0x6000], data[256];
    memcpy(bank_a, flash + BK_LO, sizeof bank_a);
    memcpy(pad_store, flash + 0xE4000u, sizeof pad_store);
    assert(bk_read(9, 0, data, sizeof data) == 0 && data[240] == 0);
    assert(ub_wire_bank(0) == 0 && ub_wire_bank(1) >= UB_BANKS && ub_wire_bank(2) == 1 && ub_wire_bank(3) == 2);
    assert(ub_bank_letter(0) == 'A' && ub_bank_letter(1) == 'C' && ub_bank_letter(2) == 'D');
    for (unsigned bank = 1; bank < UB_BANKS; bank++) {
        for (unsigned slot = 0; slot < UB_SLOTS; slot++) {
            memset(data, slot ^ (bank * 23u), sizeof data);
            assert(bk_stage(bank * UB_OBJS + slot / UB_PER, slot % UB_PER * 256, data, sizeof data) == 0);
        }
        memset(data, 41 + bank, 14);
        assert(bk_stage(bank * UB_OBJS + 8, 2048 + 127 * 14, data, 14) == 0 && bk_flush() == 0);
    }
    /* A staged overwrite in D must leave its previous data current on reboot. */
    data[0] = 0xff;
    assert(bk_stage(18, 0, data, 1) == 0);
    bk_init();
    for (unsigned bank = 1; bank < UB_BANKS; bank++) {
        for (unsigned slot = 0; slot < UB_SLOTS; slot++) {
            assert(bk_read(bank * UB_OBJS + slot / UB_PER, slot % UB_PER * 256, data, sizeof data) == 0);
            for (unsigned i = 0; i < sizeof data; i++) assert(data[i] == (slot ^ (bank * 23u)));
        }
        assert(bk_read(bank * UB_OBJS + 8, 2048 + 127 * 14, data, 14) == 0 && data[0] == 41 + bank);
    }
    assert(!memcmp(bank_a, flash + BK_LO, sizeof bank_a));
    assert(!memcmp(pad_store, flash + 0xE4000u, sizeof pad_store));
}

int main(void)
{
    uint8_t patches[128][256], extensions[128][14], buf[256];
    for (unsigned a = 0; a < sizeof flash; ++a)
        flash[a] = (uint8_t)((a >> 12) ^ (a >> 8) ^ a);
    memcpy(before, flash, sizeof flash);
    ub_scan();
    for (unsigned s = 0; s < 128; ++s) assert(ub_filled(s));
    char name[10];
    ub_name(7, name);
    assert(!memcmp(name, "JP Bass MS", 10));
    assert(!memcmp(ub_bytes(1) + 240, "KraftLd MS", 10));
    fv_load();
    assert(fv.n == 16 && fv.p[0] == PU_0 + 7 && fv.p[2] == PU_0 + 1);
    assert(bk_read(0, 7 * 256 + 240, buf, 10) == 0 && !memcmp(buf, "JP Bass MS", 10));
    assert(bk_read(0, 256 + 240, buf, 10) == 0 && !memcmp(buf, "KraftLd MS", 10));
    assert(!memcmp(flash, before, sizeof flash));
    uint8_t edit = 13;
    assert(bk_stage(0, 0, &edit, 1) == 0 && bk_flush() == 0);
    bk_init();
    assert(bk_read(0, 256, buf, 256) == 0 && !memcmp(buf, elite_factory + 256, 256));
    for (unsigned s = 0; s < 128; ++s) {
        for (unsigned i = 0; i < 256; ++i) patches[s][i] = (s + i) & 127;
        snprintf((char *)&patches[s][240], 10, "Slot %03u", s);
        if (s == 77) memcpy(patches[s] + 240, "Lead", 5);
        for (unsigned i = 0; i < 14; ++i) extensions[s][i] = s ^ i;
        assert(bk_stage(s / 15, (s % 15) * 256, patches[s], 256) == 0);
    }
    for (unsigned s = 0; s < 128; ++s)
        assert(bk_stage(8, 2048 + s * 14, extensions[s], 14) == 0);
    assert(bk_flush() == 0);
    for (unsigned i = 0; i < OBJ_PAD; ++i)
        assert(st_save(i, &i, sizeof i) == 0);
    test_pad_gesture();
    test_pad_copies();
    test_extra_banks();
    fv.n = 16;
    for (unsigned i = 0; i < 16; ++i) fv.p[i] = PU_0 + i * 7;
    fv.p[2] = PU_0 + 77;
    assert(fv_put() == 0);
    /* Simulate a power cycle after staging another write but before commit. */
    assert(bk_stage(0, 0, patches[9], 256) == 0);
    memset(&fv, 0, sizeof fv);
    bk_init();
    fv_load();
    assert(fv.n == 16);
    for (unsigned i = 0; i < 16; ++i) assert(fv.p[i] == PU_0 + (i == 2 ? 77 : i * 7));
    for (unsigned s = 0; s < 128; ++s) {
        assert(bk_read(s / 15, (s % 15) * 256, buf, 256) == 0 && !memcmp(buf, patches[s], 256));
        assert(bk_read(8, 2048 + s * 14, buf, 14) == 0 && !memcmp(buf, extensions[s], 14));
    }
    for (unsigned i = 0; i < OBJ_PAD; ++i) {
        unsigned result;
        assert(st_load_part(i, 0, &result, sizeof result) == sizeof result && result == i);
    }
    unsigned lead = fv.p[2] - PU_0;
    assert(bk_read(lead / 15, (lead % 15) * 256 + 240, buf, 5) == 0 && !strcmp((char *)buf, "Lead"));
    assert(!memcmp(before, flash, 0x9D000u));
    assert(!memcmp(before + BK_HI, flash + BK_HI, BK_EXT_LO - BK_HI));
    assert(!memcmp(before + BK_EXT_HI, flash + BK_EXT_HI, 0xE4000u - BK_EXT_HI));
    assert(!memcmp(before + 0xEA000u, flash + 0xEA000u, sizeof flash - 0xEA000u));
    puts("PASS: 128 patches and extensions, 16 favorites, pad 3 = Lead, interrupted save, protected bytes identical");
    puts("PASS: tap, one-shot long press, page cancellation, 16 independent pad snapshots and extensions");
    puts("PASS: 256 additional patches and extensions, separate journals, legacy INIT and new bank indices");
    return 0;
}
