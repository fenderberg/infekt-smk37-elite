/* SPDX-License-Identifier: GPL-3.0-only */
/* V1 records stay at their original offsets. V2 and V3 share the same record
 * layout and location. V3 marks the patch indices used by the C/D firmware. */
#define EL_PAD_STRIDE 288u
#define EL_PANEL_START 128u
#define EL_SEQ_START 3136u
#define EL_PAD_BASE 3u   /* sx_edit 0 = bank, 1 = single, 2 = random, 3..18 = pad */
#define EL_PADS_PER_OBJ 6u
#define EL_PAD_V2_STRIDE 576u
typedef struct {
    uint8_t tag[4], origin_lo, origin_hi, data[SH_LEN];
} elite_pad_v1;
typedef struct {
    uint8_t origin_lo, origin_hi, data[SH_LEN];
} elite_pad_part;
typedef struct {
    uint8_t tag[4];
    elite_pad_part part[2];
    uint8_t mode, split, voices_a, dynamic, send_b, max_voices, latency;
    uint8_t uni, uni_mono, uni_extra, uni_auto, steal;
    uint8_t vol[2], vol_cc[2], midi_a, midi_b, out_a, routing;
    uint8_t edit_part, tempo;
} elite_pad_record;
static elite_pad_record elite_pad_buf;
_Static_assert(sizeof(elite_pad_record) <= EL_PAD_V2_STRIDE && EL_PAD_V2_STRIDE * EL_PADS_PER_OBJ <= PLAT_STORE_MAX &&
               (OBJ_NOBJ - OBJ_PAD) * EL_PADS_PER_OBJ >= 16u, "multi pad storage bounds");
_Static_assert(sizeof(elite_pad_v1) <= EL_PAD_STRIDE, "legacy pad record size");
_Static_assert(EL_PANEL_START + 12 * EL_PAD_STRIDE <= PLAT_STORE_MAX &&
               EL_SEQ_START + 2 * EL_PAD_STRIDE <= PLAT_STORE_MAX, "legacy pad storage bounds");
_Static_assert(SQ_XPER * SQ_XREC <= EL_SEQ_START && OBJ_SEQX + 2 == OBJ_DRUMX,
               "legacy pad records follow the sequencer records");

static int elite_pad_read_v1(unsigned pad, elite_pad_v1 *r)
{
    const uint32_t obj = pad < 12 ? OBJ_PANEL : OBJ_SEQX + (pad - 12) / 2;
    const uint32_t off = pad < 12 ? EL_PANEL_START + pad * EL_PAD_STRIDE : EL_SEQ_START + (pad % 2) * EL_PAD_STRIDE;
    return plat_store_read(obj, off, r, sizeof *r) == (int)sizeof *r
        && r->tag[0] == 'P' && r->tag[1] == 'D' && r->tag[2] == 1 && r->tag[3] == pad
        && (r->origin_lo | ((uint32_t)r->origin_hi << 8)) <= ELITE_OLD_INIT;
}

static unsigned elite_pad_origin(const elite_pad_record *r, unsigned part)
{
    const elite_pad_part *p = &r->part[part];
    const unsigned origin = p->origin_lo | ((unsigned)p->origin_hi << 8);
    return r->tag[2] == 2 ? elite_old_patch(origin) : origin;
}

static int elite_pad_read(unsigned pad, elite_pad_record *r)
{
    return plat_store_read(OBJ_PAD + pad / EL_PADS_PER_OBJ, (pad % EL_PADS_PER_OBJ) * EL_PAD_V2_STRIDE,
                           r, sizeof *r) == (int)sizeof *r
        && r->tag[0] == 'P' && r->tag[1] == 'D' && (r->tag[2] == 2 || r->tag[2] == 3) && r->tag[3] == pad
        && elite_pad_origin(r, 0) <= PATCH_INIT && elite_pad_origin(r, 1) <= PATCH_INIT
        && r->mode < SY_M_N && r->split <= 127u && r->edit_part <= 1u
        && r->voices_a >= 1u && r->voices_a < SY_MAX_VOICES && r->dynamic <= 1u
        && r->send_b <= MX_SEND_PATCH && r->max_voices >= 4u && r->max_voices <= SY_MAX_VOICES
        && r->latency <= LAT_HIGH
        && r->uni <= 3u && r->uni_mono <= 5u && r->uni_extra <= 31u && (r->uni_extra & MX_UNX_L) <= 5u
        && r->uni_auto <= 1u && r->steal <= 1u
        && r->vol[0] <= 127u && r->vol[1] <= 127u && r->vol_cc[0] <= PV_CC_OFF && r->vol_cc[1] <= PV_CC_OFF
        && r->midi_a <= 16u && r->midi_b <= 16u && r->out_a < 16u
        && (r->routing & MO_B) >= 1u && (r->routing & MO_B) <= 17u
        && r->tempo >= 1u && r->tempo <= 128u;
}

static int elite_pad_write(unsigned pad, elite_pad_record *r)
{
    r->tag[0] = 'P'; r->tag[1] = 'D'; r->tag[2] = 3; r->tag[3] = (uint8_t)pad;
    return store_write(OBJ_PAD + pad / EL_PADS_PER_OBJ, (pad % EL_PADS_PER_OBJ) * EL_PAD_V2_STRIDE, r, sizeof *r);
}
