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

static const char *const elite_knob_names[EL_KNOB_COUNT] = {"K1", "K2", "K3", "K4", "K5", "K6", "K7", "K8"};
static const uint8_t elite_default_code[EL_KNOB_COUNT] = {40, 42, 59, 63, 33, 67, 105, 128 + 80};
static const char *const elite_default_name[EL_KNOB_COUNT] = {
    "CUTOFF", "RESONANCE", "AMP ATTACK", "AMP RELEASE", "OSC BALANCE", "LFO 1 RATE", "CHORUS MIX", "LFO 1 AMOUNT"
};

static const u_param_t *elite_knob_param(uint16_t code)
{
    if (!code || code > SH_LEN) return 0;
    const uint32_t byte = code - 1u;
    return byte < 256u ? pm_code(byte) : param_of(byte);
}

static uint32_t elite_knob_choices(void)
{
    pl_build();
    return 1u + pl_n + (SH_LEN - 256u);
}

static uint16_t elite_knob_choice(uint32_t i)
{
    if (!i) return 0;
    return (uint16_t)(i <= pl_n ? pl_p(i - 1u)->byte + 1u : 256u + i - pl_n);
}

static int elite_knob_set(uint32_t slot, uint16_t code)
{
    if (slot >= EL_KNOB_COUNT || (code && !elite_knob_param(code))) return 1;
    if (elite_knobs.code[slot] != code || elite_knobs_status == EL_KNOBS_FAILED) {
        elite_knobs.code[slot] = code;
        elite_knobs_status = EL_KNOBS_PENDING;
    }
    ui.d_rows = ui.d_lcd = 1;
    return 0;
}

static void elite_knob_open(void)
{
    ui.view = V_ELITE_ASSIGN;
    ui.pcur = ui.pch = 0;
    ui.msg_until = 0;
    view_reset();
}

static void elite_knob_back(void)
{
    ui.msg_until = 0;
    if (ui.pch) {
        ui.pch = 0;
        view_reset();
    } else {
        glist_go(0);
    }
}

static void elite_knob_select(int32_t delta)
{
    if (ui.pch)
        ui.psel = (uint16_t)clamp((int32_t)ui.psel + delta, 0, (int32_t)elite_knob_choices() - 1);
    else
        ui.pcur = (uint8_t)clamp((int32_t)ui.pcur + delta, 0, EL_KNOB_COUNT);
    ui.msg_until = 0;
    ui.d_rows = ui.d_lcd = 1;
}

static void elite_knob_rec(void)
{
    if (ui.pcur >= EL_KNOB_COUNT) { elite_knob_back(); return; }
    if (!ui.pch) {
        const uint32_t n = elite_knob_choices();
        const uint16_t code = elite_knobs.code[ui.pcur];
        ui.pch = 1;
        ui.psel = 0;
        for (uint32_t i = 1; i < n; ++i)
            if (elite_knob_choice(i) == code) { ui.psel = (uint16_t)i; break; }
        ui.msg_until = 0;
    } else {
        const uint16_t code = elite_knob_choice(ui.psel);
        const u_param_t *p = elite_knob_param(code);
        char name[24] = "";
        elite_knob_set(ui.pcur, p ? code : 0);
        ui.pch = 0;
        if (p) p_name(p, name);
        else text_cat(name, "DEFAULT");
        app_say(elite_knob_names[ui.pcur], name);
    }
    ui.d_rows = ui.d_lcd = 1;
}

static void elite_knob_list_item(uint32_t i, char *line, char *pre, uint32_t *flags)
{
    (void)pre;
    (void)flags;
    if (i >= EL_KNOB_COUNT) { text_cat(line, "BACK"); return; }
    const u_param_t *p = elite_knob_param(elite_knobs.code[i]);
    text_cat(line, elite_knob_names[i]);
    text_cat(line, "  ");
    if (p) p_name(p, line);
    else text_cat(line, elite_default_name[i]);
}

static void elite_knob_choice_item(uint32_t i, char *line, char *pre, uint32_t *flags)
{
    (void)pre;
    (void)flags;
    if (!i) {
        text_cat(line, "DEFAULT\t");
        text_cat(line, elite_default_name[ui.pcur]);
    } else {
        const u_param_t *p = i <= pl_n ? pl_p(i - 1u) : param_of(255u + i - pl_n);
        if (p) p_name(p, line);
    }
}

static void elite_knob_flush(void)
{
    if (elite_knobs_status != EL_KNOBS_PENDING || sp_runs() || plat_ms() - st_busy_t < STORE_IDLE_MS) return;
    if (store_write(OBJ_LSET, EL_KNOB_OFF, &elite_knobs, sizeof elite_knobs)) {
        elite_knobs_status = EL_KNOBS_FAILED;
        app_say("KNOB ASSIGN", "SAVE FAILED");
    } else elite_knobs_status = EL_KNOBS_SAVED;
}

static void elite_home_knob(uint32_t k, int32_t delta, int patch_page)
{
    const u_param_t *p = patch_page ? elite_knob_param(elite_knobs.code[k]) : 0;
    if (p) {
        param_turn(p, k, delta, -1);
        return;
    }
    const uint32_t by = elite_default_code[k];
    const uint32_t value = (uint32_t)clamp((int)shadow[by] + knob_steps(k, delta), 0, 127);
    if (value != shadow[by]) edit_set(by, value, plat_ms());
    if (k == 7u) {
        char amount[8];
        put_sint(amount, (int32_t)value - 64, 1);
        app_say(elite_default_name[k], amount);
    } else elite_value(elite_default_name[k], value);
}

static uint32_t elite_active_pad(void)
{
    if (sx_edit >= EL_PAD_BASE) {
        const uint32_t p = sx_edit - EL_PAD_BASE;
        return p < FV_N && (elite_saved_pads & (1u << p)) &&
            (!(elite_multi_pads & (1u << p)) || sx_o == sx_edit) ? p : FV_N;
    }
    for (uint32_t p = 0; p < fv.n; ++p)
        if (!(elite_saved_pads & (1u << p)) && fv.p[p] == set.patch && patch_filled(set.patch)) return p;
    return FV_N;
}

typedef struct {
    const char *title;
    int16_t row[2];                     /* K1–K4 and K5–K8; -1 is an empty row */
} elite_edit_page;

static uint32_t elite_edit_count(uint32_t menu)
{
    switch (menu) {
    case M_ARP: return 1;
    case M_ENV: return 2;
    case M_LFO: return 5;
    case M_FX: return 6u + (U_NSHG != 0u ? 2u : 0u);
    default:    return 0;
    }
}

static elite_edit_page elite_fx_page(uint32_t page)
{
    const int32_t first = (int32_t)group_r0(menu_g0(M_FX));
    /* FX starts with three delay/reverb rows, followed by phaser, chorus,
     * distortion, EQ, input and output in U_GRP order. */
    switch (page) {
    case 0: return (elite_edit_page){"DELAY / REVERB", {2, fx_class(shadow) == 2u ? 1 : first + 1}};
    case 1: return (elite_edit_page){"FX CLOCK / LEVEL", {first, ROW_LEVEL}};
    case 2: return (elite_edit_page){"PHASER", {first + 3, first + 4}};
    case 3: return (elite_edit_page){"CHORUS", {first + 5, first + 6}};
    case 4: return (elite_edit_page){"DIST / INPUT", {first + 7, first + 10}};
    case 5: return (elite_edit_page){"EQ", {first + 8, first + 9}};
#ifdef HYB_SHIMMER
    case 6: return (elite_edit_page){"SHIMMER", {ROW_SHIM, first + 12}};
    case 7: return (elite_edit_page){"SHIMMER GLIDE", {first + 13, -1}};
#endif
    default: return (elite_edit_page){"FX", {-1, -1}};
    }
}

static elite_edit_page elite_edit_current(void)
{
    switch (ui.menu) {
    case M_ARP:
        return (elite_edit_page){"ARP", {ROW_GROOVE - 1u, ROW_GROOVE}};
    case M_ENV: {
        const int32_t env = (int32_t)menu_b0(M_ENV);
        const int32_t slopes = (int32_t)group_r0(menu_g0(M_ENV));
        const int32_t velocity = (int32_t)group_r0(menu_g0(M_SEL1) + 4u);
        if (ui.pos) return (elite_edit_page){"ENV SLOPES / VEL", {slopes, velocity}};
        return (elite_edit_page){"FILTER / AMP ENV", {env + 1, env}};
    }
    case M_LFO: {
        static const char *const titles[] = {"LFO 1", "LFO 1 ROUTES", "LFO 2", "LFO 2 ROUTES", "LFO 3"};
        const uint32_t lfo = ui.pos / 2u;
        const int32_t main = (int32_t)(menu_b0(M_LFO) + lfo);
        const int32_t more = (int32_t)group_r0(menu_g0(M_LFO) + lfo);
        if (ui.pos & 1u) return (elite_edit_page){titles[ui.pos], {more + 1, more + 2}};
        return (elite_edit_page){titles[ui.pos], {main, more}};
    }
    default:
        return elite_fx_page(ui.pos);
    }
}

static void elite_edit_step(int direction)
{
    const int count = (int)elite_edit_count(ui.menu);
    ui.pos = (uint8_t)((ui.pos + count + direction) % count);
    overlay_off();
    ui.msg_until = 0;
    view_reset();
}

static int elite_edit_button(uint32_t menu)
{
    if (!elite_edit_count(menu)) return 0;
    if (ui.view != V_ELITE || ui.menu != menu) {
        ui.view = V_ELITE;
        ui.menu = (uint8_t)menu;
        ui.pos = 0;
        ui.msg_until = 0;
        view_reset();
    } else if (menu == M_ARP) {
        const uint32_t mode = shadow[ELITE_ARP_MODE] ? 0u : elite_arp_last[ed_part];
        edit_set(ELITE_ARP_MODE, mode, plat_ms());
        ui.d_rows = 1;
        say_on("ARP", mode);
    } else {
        elite_edit_step(1);
    }
    return 1;
}

static int elite_edit_part_a(void)
{
    if (ui.menu != M_FX || !ed_part) return 0;
    const elite_edit_page page = elite_edit_current();
    for (uint32_t slot = 0; slot < 2; ++slot) {
        if (page.row[slot] < 0) continue;
        const u_row_t *row = &U_ROW[page.row[slot]];
        for (uint32_t k = 0; k < 4; ++k)
            if (row->p[k].label[0] && p_parta(&row->p[k])) return 1;
    }
    return 0;
}

static void elite_edit_knobs(void)
{
    plat_smk_raw_knobs(1);
    for (uint32_t k = 0; k < 8; ++k) {
        const int32_t delta = plat_smk_knob((int)k);
        if (!delta) continue;
        const int32_t row = elite_edit_current().row[k / 4u];
        if (row < 0) continue;
        const u_param_t *p = &U_ROW[row].p[k % 4u];
        if (!p->label[0]) continue;
        /* These pages can highlight either row; param_turn's column update
         * only knows about the top row. */
        param_turn(p, k, delta, -1);
        if (ui.lastp == p && ui.edit_t) ui.last = (int8_t)k;
    }
}

static void elite_panel(void)
{
    const int home = (ui.view == V_QUICK && !ui.qpos && !fv.ed) || ui.view == V_PLAY;
    const int patch_page = home && ui.view == V_QUICK;
    const int steps = ui.view == V_SEQ;
    uint32_t held;
    uint32_t hits = plat_smk_pad_hits(&held);
    static uint32_t last_buttons;
    uint32_t buttons = plat_smk_buttons(), pressed = buttons & ~last_buttons;
    last_buttons = buttons;
    elite_wheels();
    plat_smk_raw_knobs(home || ui.view == V_ELITE || ui.view == V_ELITE_GLO);
    elite_hold_mode(home && (pressed & (1u << SB_FADER_BANK)));
    const int glo = ui.view == V_ELITE_GLO || elite_glo_nested();
    if (!home && !glo && (pressed & (1u << SB_FADER_BANK))) app_say("F1 VOL  F2 DECAY", "F3 SUST  F4 FX");
    if (!home && !glo && ui.view != V_ELITE && (pressed & (1u << SB_KNOB_BANK)))
        app_say("K1-4 FILTER / ENV", "K8 LFO1 AMOUNT");
    int browse = !!(pressed & (1u << SB_RIGHT)) - !!(pressed & (1u << SB_LEFT));
    if (steps && browse) seq_blk(browse);
    if (glo) elite_glo_pad_input(hits, browse);
    if (ui.view == V_ELITE && browse && elite_edit_count(ui.menu) > 1u) elite_edit_step(browse);
    if (browse && ui.view == V_ELITE_ASSIGN) elite_knob_select(browse);
    if (browse && ui.view == V_GLIST && ui.menu == M_MTX) qa_select(browse);
    int scroll = elite_scroll(buttons, pressed, home);
    if (home) {
        for (uint32_t k = 0; k < EL_KNOB_COUNT; ++k) {
            const int32_t delta = plat_smk_knob((int)k);
            if (delta) elite_home_knob(k, delta, patch_page);
        }
        int switch_bank = !!(pressed & (1u << SB_KNOB_BANK));
        if (scroll || switch_bank) elite_browse(scroll, switch_bank);
    }
    elite_faders(home);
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
    const uint32_t active_pad = home ? elite_active_pad() : FV_N;
    const int glow = ui.view == V_ELITE_GLO || elite_glo_nested();
    for (uint32_t pad = 0; pad < 16u; ++pad) {
        uint32_t rgb = pad == active_pad ? 0x008040u : 0;
        if (home && !patch_page && !rgb && ((elite_saved_pads & (1u << pad)) || (pad < fv.n && patch_filled(fv.p[pad]))))
            rgb = 0x000608u;
        if (steps && (sqp.st[sqv.blk[0] * SQ_N + pad].ev & SQ_ON))
            rgb = 0x604000u;
        if (glow) rgb = elite_glo_pad_color(pad);
        plat_smk_pad_rgb((int)pad, rgb);
    }
}
