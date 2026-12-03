#!/usr/bin/env python3
"""Check Elite GLO coverage and exercise the panel routing without hardware."""
from collections import Counter
from pathlib import Path
import os
import re
import subprocess
from tempfile import TemporaryDirectory

FM1 = Path(__file__).resolve().parents[3] / "fm1"
app = (FM1 / "app.c").read_text(encoding="utf-8")
glo = (FM1 / "elite_glo.c").read_text(encoding="utf-8")

def section(source, first, last):
    start = source.index(first)
    return source[start:source.index(last, start)]

usb = section(app, "#elif defined(HYB_MULTI)   /* the USB build with two parts", "static const uint8_t GLO_PN")
pages = re.findall(r"\bG_[A-Z0-9]+\b", usb)
grid = re.findall(r'\{(G_[A-Z0-9]+), "', section(glo, "EG_PAGES[]", "EG_SECTIONS["))
delegated = {"G_KIT", "G_VSKIP", "G_VNORM", "G_VRST", *(f"G_VK{k}" for k in range(7))}
containers = set("G_BACK G_VELO G_MULTI G_MIDI G_AUDIO G_SEQ G_ABOUT G_ACH G_BCH G_INP G_OUT G_CLKP".split())
assert Counter(grid) == Counter(g for g in pages if g not in delegated | containers)
print(f"PASS: {len(grid)} unique global settings in the grid, with KIT and CALIBRATE controls delegated")

enums = section(app, "enum { G_NONE", "_Static_assert(SQ_PARP")
logic = section(glo, "enum { EG_ALG", "static void elite_glo_text")
host = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#define UI_LATE
#define HYB_MULTI
#define HYB_VELO
#define FM1B_BLE 0
""" + enums + r"""
enum { V_QUICK, V_GLO, V_KIT, V_ELITE_GLO, SY_M_SINGLE, SY_M_LAYER };
static struct { uint8_t view, gch, gpage, gpos, glo_t, d_rows, msg_until; } ui;
static struct { uint8_t dseq, ask, dirty_t; } kv;
static struct { uint8_t mx_mode; } set = {SY_M_LAYER};
static int32_t values[G_N], detents[8];
static unsigned enters, saves, old_enters, old_selects, raw, cm_ed, st_busy_t;
static int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static void view_reset(void) { ui.d_rows = 1; }
static void qa_go(unsigned pos) { assert(pos == 0); ui.view = V_QUICK; }
static void kit_open(void) { ui.view = V_KIT; kv.dseq = 0; }
static int kit_rec(void) { old_enters++; return 1; }
static void kit_knob(unsigned k, int d) { assert(k == 4 && d); old_selects++; }
static void glo_rec(void) { old_enters++; }
static void glo_up(void) { cm_ed = 0; }
static void glo_select(int d) { assert(d); old_selects++; }
static void sv_page(void) { saves++; ui.glo_t = 0; }
static uint32_t plat_ms(void) { return 2000; }
static void plat_smk_raw_knobs(int enable) { raw = enable; }
static int32_t plat_smk_knob(int k) { int d = detents[k]; detents[k] = 0; return d; }
static int32_t knob_steps(unsigned k, int e) { assert(k < 8); return e; }
static int32_t glo_switch_value(unsigned g) {
    switch (g) {
    case G_KEYL: case G_ASAVE: case G_THRU: case G_VCC: case G_CLKL: case G_IUSB: case G_ITRS:
    case G_SPARP: case G_SKLAT: case G_SRQ: case G_SDOUT: case G_VON: case G_VDRUM: return values[g];
    default: return -1;
    }
}
static void glo_switch_set(unsigned g, unsigned v) { values[g] = (int32_t)v; }
static unsigned gv_n(unsigned g) { (void)g; return 128; }
static unsigned gv_get(unsigned g) { return (unsigned)values[g]; }
static void gv_set(unsigned g, unsigned v) { values[g] = (int32_t)v; }
static void glo_activate(unsigned g) {
    enters++;
    if (g == G_CC) ui.gch = G_CC;
    else if (g == G_VCAL) ui.gpage = GP_VCAL;
    else if (glo_switch_value(g) >= 0)
        values[g] = g == G_KEYL ? (values[g] + 1) % 3 : !values[g];
    else assert(g == G_PANIC);
}
""" + section(app, "static UI_LATE int glo_value", "static UI_LATE void glo_val") + logic + r"""
int main(void) {
    for (unsigned g = 0; g < G_N; ++g) if (glo_switch_value(g) < 0) values[g] = 3;
    elite_glo_open();
    assert(ui.view == V_ELITE_GLO && eg.section == EG_ALG);
    for (unsigned s = 0; s < EG_COUNT; ++s) {
        if (s == EG_KIT) continue;
        elite_glo_pad_input(1u << (EG_SECTION + s), 0);
        assert(eg.section == s && !eg.page);
        for (unsigned p = 0; p < EG_SECTIONS[s].pages; ++p) {
            const elite_glo_page *page = elite_glo_page_current();
            for (unsigned k = 0; k < page->count; ++k) {
                const unsigned g = page->cells[k].id;
                const int32_t old = values[g];
                detents[k] = 1; elite_glo_knobs();
                if (elite_glo_action(g) || s == EG_ABOUT) assert(values[g] == old && !enters);
                else {
                    assert(values[g] == old + 1 && eg.cursor == k);
                    detents[k] = -1; elite_glo_knobs();
                    assert(values[g] == old);
                }
            }
            elite_glo_open();
        }
        assert(!eg.page);
        elite_glo_pad_input(0, -1);
        assert(eg.page + 1u == EG_SECTIONS[s].pages);
        eg.cursor = elite_glo_page_current()->count - 1u;
        elite_glo_pad_input(1u << EG_DOWN, 0);
        assert(eg.cursor == elite_glo_page_current()->count - 1u);
    }
    assert(raw && !enters);
    elite_glo_section(EG_MIDI);
    elite_glo_page_step(1);
    eg.cursor = 7; elite_glo_pad_input(1u << EG_ENTER, 0);
    assert(enters == 1); /* Panic requires ENTER */
    eg.cursor = 6; elite_glo_enter();
    assert(elite_glo_nested() && ui.gch == G_CC);
    cm_ed = 1; elite_glo_back();
    assert(elite_glo_nested() && !cm_ed);
    elite_glo_back(); assert(ui.view == V_ELITE_GLO && eg.cursor == 6);
    elite_glo_section(EG_VELO); eg.cursor = 5; elite_glo_enter();
    assert(elite_glo_nested() && ui.gpage == GP_VCAL);
    elite_glo_back(); assert(ui.view == V_ELITE_GLO);
    elite_glo_section(EG_KIT);
    assert(elite_glo_nested() && elite_glo_pad_color(EG_SECTION + EG_KIT) == EG_SECTIONS[EG_KIT].color);
    elite_glo_cursor(1); elite_glo_enter();
    assert(old_selects == 1 && old_enters == 1);
    elite_glo_back(); assert(eg.section == EG_VELO && ui.view == V_ELITE_GLO);
    ui.glo_t = 1;
    assert(elite_glo_pad_color(EG_SAVE) == 0x805000u);
    assert(!elite_glo_pad_color(4) && !elite_glo_pad_color(5) && !elite_glo_pad_color(6));
    elite_glo_pad_input(1u << EG_SAVE, 0);
    assert(saves == 1 && !ui.glo_t && elite_glo_pad_color(EG_SAVE) != 0x805000u);
    elite_glo_pad_input(1u << EG_BACK, 0); assert(ui.view == V_QUICK);
    puts("PASS: direct knob routing, separate page and cursor motion, ENTER-only actions, submenu returns and SAVE LEDs");
}
"""

with TemporaryDirectory() as work:
    code = Path(work) / "elite_glo_test.c"
    binary = Path(work) / ("elite_glo_test.exe" if os.name == "nt" else "elite_glo_test")
    code.write_text(host, encoding="utf-8")
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O2", str(code), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
