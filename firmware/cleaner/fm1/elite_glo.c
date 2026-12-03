/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by app.c for the SMK-37 Elite. */
enum { EG_ALG, EG_MIDI, EG_MULTI, EG_AUDIO, EG_SEQ, EG_VELO, EG_KIT, EG_ABOUT, EG_COUNT };
enum { EG_UP, EG_DOWN, EG_ENTER, EG_BACK, EG_SAVE = 7, EG_SECTION = 8 };

typedef struct { uint8_t id; char label[9]; } elite_glo_cell;
typedef struct { uint8_t count; elite_glo_cell cells[8]; } elite_glo_page;

static const elite_glo_page EG_PAGES[] = {
    {3, {{G_TR, "TRANSP"}, {G_KEYL, "LIGHTS"}, {G_ASAVE, "AUTO SV"}}},
    {8, {{G_CH, "A IN"}, {G_OCH, "A OUT"}, {G_MCHB, "B IN"}, {G_BOUT, "B OUT"},
         {G_DRCH, "DRUM CH"}, {G_THRU, "THRU"}, {G_VCC, "CC 7 VOL"}, {G_CLKL, "CLK LOCK"}}},
    {8, {{G_CLK, "CLOCK"}, {G_CSRC, "CLK SRC"}, {G_CLKO, "CLK OFFS"}, {G_OTO, "OUT PORT"},
         {G_IUSB, "IN USB"}, {G_ITRS, "IN TRS"}, {G_CC, "MIDI CC"}, {G_PANIC, "PANIC"}}},
    {8, {{G_MMODE, "MODE"}, {G_MEDIT, "EDIT"}, {G_MSPLIT, "SPLIT"}, {G_MDYN, "ALLOC"},
         {G_MVOI, "VOICES"}, {G_MSEND, "B SEND"}, {G_MVOA, "VOL A"}, {G_MVOB, "VOL B"}}},
    {2, {{G_MVCA, "VOL A CC"}, {G_MVCB, "VOL B CC"}}},
    {8, {{G_LAT, "LATENCY"}, {G_MAXV, "MAX VCE"}, {G_UNI, "UNI SNGL"}, {G_UNIL, "UNI MULT"},
         {G_UNIM, "MONO UNI"}, {G_UAUTO, "UNI AUTO"}, {G_STEAL, "STEAL"}, {G_VOL, "SYN VOL"}}},
    {4, {{G_ENG, "ENGINE"}, {G_RVQ, "REVERB"}, {G_OSC, "OSC"}, {G_FLT, "FILT KN"}}},
    {7, {{G_SPARP, "PAT ARP"}, {G_SKLAT, "KEY LTCH"}, {G_SRQ, "REC QNT"}, {G_SPCNT, "PRECNT"},
         {G_SBASE, "BASE A"}, {G_SBASEB, "BASE B"}, {G_SDOUT, "DRUM OUT"}}},
    {6, {{G_VON, "VELOCITY"}, {G_VFIX, "FIXED"}, {G_VCRV, "CURVE"}, {G_VSENS, "SENS"},
         {G_VDRUM, "DRUM ACC"}, {G_VCAL, "CALIBR"}}},
    {5, {{G_VER, "VERSION"}, {G_BY, "AUTHOR"}, {G_KOFI, "SUPPORT"}, {G_DIAG, "DIAG"},
         {G_TRSD, "TRS IN"}}},
};
static const struct { const char *name; uint8_t first, pages; uint32_t color; } EG_SECTIONS[EG_COUNT] = {
    [EG_ALG]   = {"ALG",   0, 1, 0x306048u}, [EG_MIDI] = {"MIDI",  1, 2, 0x105060u},
    [EG_MULTI] = {"MULTI", 3, 2, 0x50205Cu}, [EG_AUDIO]= {"AUDIO", 5, 2, 0x804000u},
    [EG_SEQ]   = {"SEQ",   7, 1, 0x503000u}, [EG_VELO] = {"VELO",  8, 1, 0x204080u},
    [EG_KIT]   = {"KIT",   0, 0, 0x702000u}, [EG_ABOUT]= {"ABOUT", 9, 1, 0x404040u},
};
static struct { uint8_t section, page, cursor, sub; } eg;
enum { EG_GRID, EG_CC, EG_CAL, EG_DRUM_KIT };

static const elite_glo_page *elite_glo_page_current(void)
{
    return &EG_PAGES[EG_SECTIONS[eg.section].first + eg.page];
}

static int elite_glo_nested(void)
{
    if (eg.sub == EG_CC) return ui.view == V_GLO && ui.gch == G_CC;
    if (eg.sub == EG_CAL) return ui.view == V_GLO && ui.gpage == GP_VCAL;
    return eg.sub == EG_DRUM_KIT && ui.view == V_KIT && !kv.dseq;
}

static void elite_glo_grid(void)
{
    eg.sub = EG_GRID;
    ui.view = V_ELITE_GLO;
    ui.gch = G_NONE;
    ui.msg_until = 0;
    view_reset();
}

static void elite_glo_section(uint32_t section)
{
    cm_ed = 0;
    if (section == EG_KIT) {
        eg.sub = EG_DRUM_KIT;
        kit_open();
        return;
    }
    eg.section = (uint8_t)section;
    eg.page = eg.cursor = 0;
    elite_glo_grid();
}

static void elite_glo_page_step(int direction)
{
    const int count = EG_SECTIONS[eg.section].pages;
    eg.page = (uint8_t)((eg.page + count + direction) % count);
    eg.cursor = 0;
    elite_glo_grid();
}

static void elite_glo_open(void)
{
    if (ui.view == V_ELITE_GLO) elite_glo_page_step(1);
    else if (elite_glo_nested()) {
        cm_ed = 0;
        elite_glo_grid();
    } else elite_glo_section(eg.section);
}

static int elite_glo_action(uint32_t g)
{
    return g == G_CC || g == G_VCAL || g == G_PANIC;
}

static void elite_glo_enter(void)
{
    if (elite_glo_nested()) {
        if (eg.sub == EG_DRUM_KIT) kit_rec();
        else glo_rec();
        if (!elite_glo_nested()) elite_glo_grid();
        return;
    }
    const uint32_t g = elite_glo_page_current()->cells[eg.cursor].id;
    if (glo_switch_value(g) >= 0 || g == G_PANIC) glo_activate(g);
    else if (g == G_CC || g == G_VCAL) {
        eg.sub = g == G_CC ? EG_CC : EG_CAL;
        ui.view = V_GLO;
        ui.gpage = g == G_CC ? GP_MIDI : GP_VELO;
        ui.gpos = 0;
        ui.gch = G_NONE;
        glo_activate(g);
    }
}

static void elite_glo_back(void)
{
    if (ui.view == V_ELITE_GLO) {
        ui.msg_until = 0;
        qa_go(0);
    } else if (eg.sub == EG_CC && cm_ed) {
        glo_up();
    } else {
        kv.ask = 0;
        elite_glo_grid();
    }
}

static void elite_glo_cursor(int direction)
{
    if (elite_glo_nested()) {
        if (eg.sub == EG_DRUM_KIT) kit_knob(4u, direction);
        else glo_select(direction);
    } else {
        const uint32_t n = elite_glo_page_current()->count;
        eg.cursor = (uint8_t)clamp((int32_t)eg.cursor + direction, 0, (int32_t)n - 1);
        ui.msg_until = 0;
        ui.d_rows = 1;
    }
}

static void elite_glo_knobs(void)
{
    const elite_glo_page *page = elite_glo_page_current();
    plat_smk_raw_knobs(1);
    for (uint32_t k = 0; k < 8; ++k) {
        const int32_t delta = plat_smk_knob((int)k);
        if (!delta || k >= page->count || eg.section == EG_ABOUT) continue;
        const uint32_t g = page->cells[k].id;
        const int32_t sw = glo_switch_value(g);
        eg.cursor = (uint8_t)k;
        ui.msg_until = 0;
        ui.d_rows = 1;
        st_busy_t = plat_ms();
        if (sw >= 0) {
            const int32_t v = g == G_KEYL ? clamp(sw + delta, 0, 2) : delta > 0;
            if (v != sw) glo_switch_set(g, (uint32_t)v);
        } else if (glo_value(g)) {
            if (g == G_MEDIT && set.mx_mode == SY_M_SINGLE) continue;
            const int32_t v = (int32_t)gv_get(g), n = (int32_t)gv_n(g);
            const int32_t val = clamp(v + (n > 20 ? knob_steps(k, delta) : delta), 0, n - 1);
            if (v != val) gv_set(g, (uint32_t)val);
        }
    }
}

static void elite_glo_pad_input(uint32_t hits, int page_direction)
{
    if (hits & (0xFFu << EG_SECTION)) {
        elite_glo_section((uint32_t)__builtin_ctz(hits >> EG_SECTION));
        return;
    }
    if (hits & (1u << EG_BACK)) { elite_glo_back(); return; }
    if (page_direction && ui.view == V_ELITE_GLO) elite_glo_page_step(page_direction);
    const int delta = (int)(hits >> EG_DOWN & 1u) - (int)(hits >> EG_UP & 1u);
    if (delta) elite_glo_cursor(delta);
    if (hits & (1u << EG_ENTER)) elite_glo_enter();
    if ((hits & (1u << EG_SAVE)) && (ui.view == V_ELITE_GLO || elite_glo_nested())) sv_page();
}

static uint32_t elite_glo_pad_color(uint32_t pad)
{
    if (pad >= EG_SECTION) {
        const uint32_t section = eg.sub == EG_DRUM_KIT ? EG_KIT : eg.section;
        return pad - EG_SECTION == section ? EG_SECTIONS[section].color : 0x080808u;
    }
    if (pad == EG_SAVE) return (ui.view == V_KIT ? kv.dirty_t : ui.glo_t) ? 0x805000u : 0x080400u;
    static const uint32_t rgb[4] = {0x103860u, 0x103860u, 0x006020u, 0x600A0Au};
    return pad < 4u ? rgb[pad] : 0u;
}

static void elite_glo_text(uint32_t g, char *value)
{
    if (elite_glo_action(g)) text_cat(value, "ENTER");
    else if (g == G_VER) text_cat(value, HYB_DISPLAY_VERSION);
    else if (g == G_BY) text_cat(value, "J0KERPACK");
    else if (g == G_KOFI) text_cat(value, "KO-FI");
    else if (g == G_DIAG || g == G_TRSD) about_diag(g, value);
    else glo_val(g, value);
}

static int elite_glo_dim(uint32_t g)
{
    return set.mx_mode == SY_M_SINGLE && (g == G_MEDIT || g == G_MCHB || g == G_BOUT || g == G_MSPLIT ||
           g == G_MDYN || g == G_MVOI || g == G_MSEND || g == G_MVOB || g == G_MVCB);
}

#define EG_CELL_H 61
static void elite_glo_body(int32_t height)
{
    const elite_glo_page *page = elite_glo_page_current();
    for (uint32_t k = 0; k < page->count; ++k) {
        const int32_t y = (int32_t)(k / 4u) * EG_CELL_H;
        if (y + EG_CELL_H <= -cv_oy || y >= cv_y1 - cv_oy) continue;
        const int32_t x = UI_COL_X(k % 4u);
        const uint32_t g = page->cells[k].id;
        const int cursor = k == eg.cursor;
        const uint16_t color = elite_glo_dim(g) ? U_DIMTXT : cursor ? U_LCDTXT : U_VALON;
        char value[24] = "";
        elite_glo_text(g, value);
        while (value[0] && text_w(&FONT_XS, value) > UI_COL_W - 7) value[text_len(value) - 1u] = 0;
        cv_rect(x, y + 2, UI_COL_W - 3, EG_CELL_H - 5, cursor ? mix565(U_BG, u_acc, 50u) : U_ROWOFF);
        u_text_fit(x + UI_COL_C, y + 9, UI_COL_W - 7, page->cells[k].label, color);
        u_text_fit(x + UI_COL_C, y + 27, UI_COL_W - 7, value, color);
    }
    if (height <= -cv_oy || 2 * EG_CELL_H >= cv_y1 - cv_oy) return;
    const uint32_t g = page->cells[eg.cursor].id;
    char value[24] = "";
    if (g == G_VER) flash_about(value);
    else elite_glo_text(g, value);
    cv_rect(3, 2 * EG_CELL_H + 2, 226, 1, U_DIMTXT);
    u_text_fit(116, 2 * EG_CELL_H + 7, 226, G_NAME[g], U_LCDTXT);
    u_text_fit(116, 2 * EG_CELL_H + 24, 226, value, U_VALON);
}
