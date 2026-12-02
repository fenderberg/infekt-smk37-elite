/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by app.c, in the main loop. The native keyboard path handles the
 * middle 27 keys. Remember each outer key's note across octave changes. */
static void elite_outer_up(uint32_t changes)
{
    for (; changes; changes &= changes - 1u) {
        unsigned k = (unsigned)__builtin_ctz(changes);
        if (!elite_outer_notes[k]) continue;
        unsigned n = elite_outer_notes[k] - 1u;
        if (hold_on && !fv_aud) hold_set(n); else key_up_off(n);
        elite_outer_notes[k] = 0;
    }
}

static void elite_outer_down(uint32_t changes)
{
    for (; changes; changes &= changes - 1u) {
        unsigned k = (unsigned)__builtin_ctz(changes), physical = k < 5 ? k : k + 27;
        int n = 48 + (int)physical + 12 * set.oct + set.tr;
        if (n < 0 || n >= 128) continue;
        unsigned v = plat_smk_vel((int)physical);
        if (!v) v = 1;
        if (hold_on && !fv_aud) {
            if (!elite_latch_note((unsigned)n, v)) continue;
        } else key_note_on(0, (unsigned)n, v);
        elite_outer_notes[k] = (uint8_t)(n + 1);
    }
}

static void elite_value(const char *name, uint32_t value)
{
    char number[8];
    put_sint(number, (int32_t)value, 0);
    app_say(name, number);
}

/* Absolute sliders. Master follows the physical position on every page.
 * The other sliders leave a freshly loaded preset alone until moved. */
static void elite_faders(int home)
{
    static uint8_t last[4], moving[4], ready, was_home;
    static uint32_t patch, buffer;
    static const uint8_t bytes[] = {60, 61, 113};
    static const char *const names[] = {"AMP DECAY", "AMP SUSTAIN", "FX SEND"};
    if (!plat_smk_faders_ready()) return;
    for (int f = 0; f < 4; ++f) {
        const uint32_t value = plat_smk_fader(f);
        if (f == 0) {
            if (!ready || value != last[0]) {
                plat_smk_set_master((value * 4096u + 63u) / 127u);
                if (ready) elite_value("MASTER VOLUME", value);
                last[0] = (uint8_t)value;
            }
        } else if (!ready || !home || !was_home || patch != set.patch || buffer != sx_edit) {
            last[f] = (uint8_t)value;
            moving[f] = 0;
        } else {
            int distance = (int)value - (int)last[f];
            if (!distance || (!moving[f] && distance > -3 && distance < 3 && value != 0 && value != 127))
                continue;
            moving[f] = 1;
            last[f] = (uint8_t)value;
            if (shadow[bytes[f-1]] != value) edit_set(bytes[f-1], value, plat_ms());
            elite_value(names[f-1], value);
        }
    }
    patch = set.patch;
    buffer = sx_edit;
    was_home = (uint8_t)home;
    ready = 1;
}

static void elite_pad_load(unsigned pad, const elite_pad_record *r)
{
    const unsigned focus = r->mode == SY_M_SINGLE ? 0u : r->edit_part;
    const unsigned tempo = sp_runs() || LN_RUN ? tp_run : r->tempo;
    hold_park_end();
    ps_select(elite_pad_origin(r, ed_part));
    for (unsigned k = 0; k < NKEYS; k++) ui.held[k] = KEY_NONE;
    set.mx_mode = r->mode;
    if (ed_part != focus) part_edit(focus);
    set.patch = (uint16_t)elite_pad_origin(r, focus);
    patch_o = (uint16_t)elite_pad_origin(r, !focus);
    sx_edit = sx_o = (uint8_t)(EL_PAD_BASE + pad);
    undo_n = 0;
    for (unsigned k = 0; k < SH_LEN; k++) {
        shadow[k] = r->part[focus].data[k];
        shadow_o[k] = r->part[!focus].data[k];
    }
    shadow[TP_BYTE] = shadow_o[TP_BYTE] = (uint8_t)(tempo - 1u);

    patch_req = -1;
    RING_PUBLISH();
    for (unsigned k = 0; k < 256u; k++) {
        pbuf[k] = (uint8_t)SHX_EB(k, r->part[0].data[k]);
        elite_pbuf_b[k] = (uint8_t)SHX_EB(k, r->part[1].data[k]);
    }
    pbuf[TP_BYTE] = elite_pbuf_b[TP_BYTE] = shadow[TP_BYTE];
    const uint32_t lock = plat_lock();
    set.mx_split = r->split;
    set.mx_nva = r->voices_a;
    set.mx_dyn = r->dynamic;
    set.mx_send = r->send_b;
    set.mx_maxv = r->max_voices;
    set.lat = r->latency;
    set.mx_uni = r->uni;
    set.mx_unim = r->uni_mono;
    set.mx_unx = r->uni_extra;
    set.mx_uauto = r->uni_auto;
    set.mx_steal = r->steal;
    pv_vol[0] = r->vol[0];
    pv_vol[1] = r->vol[1];
    set.mx_vcc[0] = r->vol_cc[0];
    set.mx_vcc[1] = r->vol_cc[1];
    set.midi_ch = r->midi_a;
    set.mx_chb = r->midi_b;
    set.out_ch = r->out_a;
    set.mo = r->routing;
    lat_req = set.lat;
    tp_run = (uint8_t)tempo;
    mx_apply();
    SHX_SYNC();
    RING_PUBLISH();
    patch_req = PATCH_REQ_BUF | PATCH_REQ_PAIR;
    plat_unlock(lock);
}

static void elite_pad_recall(unsigned pad)
{
    if (elite_saved_pads & (1u << pad)) {
        if (elite_pad_read(pad, &elite_pad_buf)) {
            elite_pad_load(pad, &elite_pad_buf);
        } else {
            elite_pad_v1 old;
            if (!elite_pad_read_v1(pad, &old)) { app_say("PAD READ FAILED", ""); return; }
            elite_multi_pads &= (uint16_t)~(1u << pad);
            ps_select(elite_old_patch(old.origin_lo | ((uint32_t)old.origin_hi << 8)));
            for (unsigned i = 0; i < SH_LEN; i++) shadow[i] = old.data[i];
            sx_edit = EL_PAD_BASE + pad;
            shadow_send();
        }
        home_sig[0] = home_sig[1] = 0;
    } else if (pad < fv.n && patch_filled(fv.p[pad])) {
        ps_go(fv.p[pad]);
    } else return;
    ui.plist_until = ui.msg_until = 0;
}

static void elite_pad_save(unsigned pad)
{
    if (sp_runs()) { app_say("STOP SEQ TO SAVE", ""); return; }
    elite_pad_record *r = &elite_pad_buf;
    for (unsigned part = 0; part < 2; part++) {
        const unsigned origin = part == ed_part ? set.patch : patch_o;
        const uint8_t *sound = part == ed_part ? shadow : shadow_o;
        r->part[part].origin_lo = (uint8_t)origin;
        r->part[part].origin_hi = (uint8_t)(origin >> 8);
        for (unsigned k = 0; k < SH_LEN; k++) r->part[part].data[k] = sound[k];
    }
    r->mode = set.mx_mode;
    r->split = set.mx_split;
    r->voices_a = set.mx_nva;
    r->dynamic = set.mx_dyn;
    r->send_b = set.mx_send;
    r->max_voices = set.mx_maxv;
    r->latency = set.lat;
    r->uni = set.mx_uni;
    r->uni_mono = set.mx_unim;
    r->uni_extra = set.mx_unx;
    r->uni_auto = set.mx_uauto;
    r->steal = set.mx_steal;
    r->vol[0] = pv_vol[0];
    r->vol[1] = pv_vol[1];
    r->vol_cc[0] = set.mx_vcc[0];
    r->vol_cc[1] = set.mx_vcc[1];
    r->midi_a = set.midi_ch;
    r->midi_b = set.mx_chb;
    r->out_a = set.out_ch;
    r->routing = set.mo;
    r->edit_part = ed_part;
    r->tempo = tp_run;
    if (elite_pad_write(pad, r)) { app_say("PAD SAVE FAILED", ""); return; }
    elite_saved_pads |= 1u << pad;
    elite_multi_pads |= 1u << pad;
    sx_edit = sx_o = (uint8_t)(EL_PAD_BASE + pad);
    home_sig[0] = home_sig[1] = 0;
    ui.plist_until = 0;
    ui.d_rows = ui.d_lcd = 1;
    elite_value("SAVED TO PAD", pad + 1u);
}

/* Decide on release for a tap, or once at the hold threshold. Changing
 * pages cancels a pending press, so SEQ steps never become pad saves. */
static void elite_patch_pads(uint32_t hits, uint32_t held, int patch_page)
{
    static uint32_t pending, down_ms[16];
    const uint32_t now = plat_ms();
    if (!patch_page) { pending = 0; return; }
    for (uint32_t p = 0; p < 16; p++) {
        const uint32_t bit = 1u << p;
        if (hits & bit) { down_ms[p] = now; pending |= bit; }
        if (!(pending & bit)) continue;
        if (now - down_ms[p] >= 1000u) elite_pad_save(p);
        else if (!(held & bit)) elite_pad_recall(p);
        else continue;
        pending &= ~bit;
    }
}

/* Sample both continuous controls together. Limit pitch jitter and MIDI traffic,
 * always sending the return to centre, including when an external port is off. */
static void elite_wheels(void)
{
    static uint32_t last_ms, last_mod;
    static int32_t last_pitch;
    uint32_t now = plat_ms();
    if (!plat_smk_faders_ready() || now - last_ms < 5u) return;
    last_ms = now;
    int32_t pitch = plat_smk_pitch();
    uint32_t mod = plat_smk_mod();
    if (pitch != last_pitch && (!pitch || pitch >= 8191 || pitch <= -8191 ||
                                pitch - last_pitch >= 16 || last_pitch - pitch >= 16)) {
        uint32_t v = (uint32_t)(pitch + 8192);
        ev_put(0xe0u, v & 127u, v >> 7);
        midi_send_ch(0xe0u, v & 127u, v >> 7);
        last_pitch = pitch;
    }
    if (mod != last_mod) {
        ev_put(0xb0u, 1u, mod);
        midi_send_ch(0xb0u, 1u, mod);
        last_mod = mod;
    }
}

/* The hardware order is A, B, C, D even though the factory bank precedes
 * the user banks in the internal patch numbering. */
static uint32_t elite_browse_patch(uint32_t index)
{
    const uint32_t bank = index / UB_SLOTS;
    return bank == 1u ? PB_0 + index % UB_SLOTS : PU_0 + ub_wire_bank(bank) * UB_SLOTS + index % UB_SLOTS;
}

static void elite_browse(int delta, int switch_bank)
{
    const int count = (UB_BANKS + 1u) * UB_SLOTS;
    int index = -1;
    if (elite_bank_b(set.patch)) index = (int)(UB_SLOTS + set.patch - PB_0);
    else if (set.patch >= PU_0 && set.patch < PATCH_INIT) {
        index = (int)(set.patch - PU_0);
        if (index >= (int)UB_SLOTS) index += UB_SLOTS;
    }
    if (switch_bank) {
        const int next = index < 0 ? 0 : (index / (int)UB_SLOTS + 1) * (int)UB_SLOTS;
        index = next % count;
        while (!patch_filled(elite_browse_patch((unsigned)index))) index = (index + 1) % count;
    }
    const int direction = delta < 0 ? -1 : 1;
    if (index < 0 && direction < 0) index = 0;
    while (delta) {
        index = (index + direction + count) % count;
        if (patch_filled(elite_browse_patch((unsigned)index))) delta -= direction;
    }
    ps_go(elite_browse_patch((unsigned)index));
}

static int elite_scroll(uint32_t buttons, uint32_t pressed, int home)
{
    static int active;
    static uint32_t start, next;
    uint32_t arrows = buttons & ((1u << SB_LEFT) | (1u << SB_RIGHT));
    int direction = (arrows == (1u << SB_RIGHT)) - (arrows == (1u << SB_LEFT));
    uint32_t now = plat_ms();
    if (!home || !direction) { active = 0; return 0; }
    if (arrows & pressed) {
        active = direction;
        start = now;
        next = now + 420u;
        return direction;
    }
    if (direction != active || (int32_t)(now - next) < 0) return 0;
    next = now + (now - start >= 1600u ? 65u : 160u);
    return direction;
}

static void elite_hold_mode(int change)
{
    if (change) {
        elite_replace ^= 1u;
        elite_mode_dirty = 1;
        app_say("HOLD / DRONE", elite_replace ? "REPLACE" : "STACK");
    }
    if (elite_mode_dirty && !sp_runs()) {
        if (store_write(OBJ_LSET, EL_HOLD_OFF, &elite_replace, 1)) app_say("HOLD MODE", "SAVE FAILED");
        elite_mode_dirty = 0;
    }
}

static void elite_panel(void)
{
    const int home = (ui.view == V_QUICK && !ui.qpos && !fv.ed) || ui.view == V_PLAY;
    const int steps = ui.view == V_SEQ;
    uint32_t held;
    uint32_t hits = plat_smk_pad_hits(&held);
    static uint32_t last_buttons;
    uint32_t buttons = plat_smk_buttons(), pressed = buttons & ~last_buttons;
    last_buttons = buttons;
    elite_wheels();
    plat_smk_raw_knobs(home);
    elite_hold_mode(home && (pressed & (1u << SB_FADER_BANK)));
    if (!home && (pressed & (1u << SB_FADER_BANK))) app_say("F1 VOL  F2 DECAY", "F3 SUST  F4 FX");
    if (!home && (pressed & (1u << SB_KNOB_BANK))) app_say("K1-4 FILTER / ENV", "K8 LFO1 AMOUNT");
    int browse = !!(pressed & (1u << SB_RIGHT)) - !!(pressed & (1u << SB_LEFT));
    if (steps && browse) seq_blk(browse);
    int scroll = elite_scroll(buttons, pressed, home);
    if (home) {
        static const uint8_t codes[] = {40, 42, 59, 63, 33, 67, 105, 128 + 80};
        static const char *const names[] = {"CUTOFF", "RESONANCE", "AMP ATTACK", "AMP RELEASE",
                                            "OSC BALANCE", "LFO 1 RATE", "CHORUS MIX", "LFO 1 AMOUNT"};
        for (uint32_t k = 0; k < sizeof codes; ++k) {
            int delta = plat_smk_knob((int)k);
            if (delta) {
                const uint32_t by = codes[k];
                const uint32_t v = (uint32_t)clamp((int)shadow[by] + knob_steps(k, delta), 0, 127);
                if (v != shadow[by]) edit_set(by, v, plat_ms());
                if (k == 7u) {
                    char amount[8];
                    put_sint(amount, (int32_t)v - 64, 1);
                    app_say(names[k], amount);
                } else elite_value(names[k], v);
            }
        }
        int switch_bank = !!(pressed & (1u << SB_KNOB_BANK));
        if (scroll || switch_bank) elite_browse(scroll, switch_bank);
    }
    elite_faders(home);
    const int patch_page = home && ui.view == V_QUICK;
    elite_patch_pads(hits, held, patch_page);
    for (uint32_t pad = 0; pad < 16u; ++pad) {
        if (!(hits & (1u << pad))) continue;
        if (home && !patch_page) elite_pad_recall(pad);
        else if (steps && !sq_busy()) {
            uint32_t s = sqv.blk[0] * SQ_N + pad;
            sqv.sel = (uint8_t)s;
            if (sqp.st[s].ev & SQ_ON) sq_step0(&sqp.st[s]);
            else sqp.st[s].ev |= SQ_ON;
            sq_dirty(s);
        }
    }
    for (uint32_t pad = 0; pad < 16u; ++pad) {
        uint32_t rgb = 0;
        if (home && (elite_saved_pads & (1u << pad))) {
            const int active = sx_edit == EL_PAD_BASE + pad &&
                               (!(elite_multi_pads & (1u << pad)) || sx_o == sx_edit);
            rgb = active ? 0x008040u : 0x000608u;
        }
        else if (home && pad < fv.n && patch_filled(fv.p[pad]))
            rgb = sx_edit < EL_PAD_BASE && fv.p[pad] == set.patch ? 0x008040u : 0x000608u;
        if (steps && (sqp.st[sqv.blk[0] * SQ_N + pad].ev & SQ_ON))
            rgb = 0x604000u;
        plat_smk_pad_rgb((int)pad, rgb);
    }
}
