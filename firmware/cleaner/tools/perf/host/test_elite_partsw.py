#!/usr/bin/env python3
"""Check the Elite part switch (PATCH held + OCT-/OCT+) without hardware."""
from pathlib import Path
import os
import re
import subprocess
from tempfile import TemporaryDirectory

FM1 = Path(__file__).resolve().parents[3] / "fm1"
unit = (FM1 / "elite_partsw.c").read_text(encoding="utf-8")

host = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { B_HOME = 6, B_OCTDN = 12, B_OCTUP = 13 };
enum { V_QUICK, V_ELITE, V_SEQ, V_DRUM };
enum { SY_M_SINGLE, SY_M_LAYER };
static struct { uint8_t view, shift_used, up_used, d_rows, d_lcd; uint32_t plist_until, shift_t, up_t; } ui;
static uint32_t plat_ms(void) { return 2000; }
static struct { uint8_t ed; } fv;
static struct { uint8_t mx_mode; } set = {SY_M_LAYER};
static uint32_t ed_part;
static unsigned homes, fv_homes, overlays, single_msgs, says;
static char said[2][16];
static void part_edit(uint32_t p) {
    if (p && set.mx_mode == SY_M_SINGLE) { single_msgs++; return; }
    ed_part = p;
}
static int fv_home(void) { fv_homes++; fv.ed = 0; return 1; }
static void overlay_off(void) { overlays++; }
static void qa_go(uint32_t pos) { assert(pos == 0); homes++; ui.view = V_QUICK; }
static void app_say(const char *a, const char *b) { says++; strcpy(said[0], a); strcpy(said[1], b); }
""" + unit + r"""
static void reset(uint8_t view, uint8_t mode, uint32_t part) {
    memset(&ui, 0, sizeof ui); fv.ed = 0; set.mx_mode = mode; ed_part = part;
    homes = fv_homes = overlays = single_msgs = says = 0; ui.view = view; ui.plist_until = 99;
}
int main(void) {
    /* tap_goes_home_on_release */
    reset(V_ELITE, SY_M_LAYER, 0);
    elite_patch_press(0); assert(homes == 0);
    elite_patch_poll(1u << B_HOME); assert(homes == 0);
    elite_patch_poll(0); assert(homes == 1 && ui.view == V_QUICK && overlays == 1 && ui.plist_until == 0);
    elite_patch_poll(0); assert(homes == 1);
    /* combo_b: page kept, no home, octave untouched */
    reset(V_ELITE, SY_M_LAYER, 0);
    elite_patch_press(0);
    assert(elite_part_combo(B_OCTUP) == 1 && ed_part == 1 && ui.up_used == 1 && ui.view == V_ELITE);
    assert(!strcmp(said[0], "PART") && !strcmp(said[1], "B") && ui.d_rows && ui.d_lcd);
        elite_patch_poll(0); assert(homes == 0);
    /* combo_a */
    reset(V_ELITE, SY_M_LAYER, 1);
    elite_patch_press(0);
    assert(elite_part_combo(B_OCTDN) == 1 && ed_part == 0 && ui.shift_used == 1);
    assert(!strcmp(said[1], "A"));
    elite_patch_poll(0); assert(homes == 0);
    /* combo_both_octs: two switches, no panic path, no octave */
    reset(V_ELITE, SY_M_LAYER, 0);
    elite_patch_press(0); elite_part_combo(B_OCTUP); elite_part_combo(B_OCTDN);
    assert(ed_part == 0 && ui.shift_used == 1 && ui.up_used == 1);
    elite_patch_poll(0); assert(homes == 0);
    /* single_has_no_b: part_edit's own message, no PART B, no home */
    reset(V_ELITE, SY_M_SINGLE, 0);
    elite_patch_press(0);
    assert(elite_part_combo(B_OCTUP) == 1 && ed_part == 0 && single_msgs == 1 && says == 0 && ui.up_used == 1);
    elite_patch_poll(0); assert(homes == 0);
    /* not_armed_passes_through / shift_first_is_not_armed */
    reset(V_ELITE, SY_M_LAYER, 0);
    assert(elite_part_combo(B_OCTUP) == 0 && elite_part_combo(B_OCTDN) == 0);
    assert(ed_part == 0 && !ui.up_used && !ui.shift_used);
    /* seq_page_ignored */
    reset(V_SEQ, SY_M_LAYER, 0);
    elite_patch_press(0);
    assert(elite_part_combo(B_OCTUP) == 1 && ed_part == 0 && ui.up_used == 1);
    elite_patch_poll(0); assert(homes == 0 && ui.view == V_SEQ);
    reset(V_DRUM, SY_M_LAYER, 1);
    elite_patch_press(0);
    assert(elite_part_combo(B_OCTDN) == 1 && ed_part == 1 && ui.shift_used == 1);
    elite_patch_poll(0); assert(homes == 0);
    /* favorites editor closed on a plain tap, as today */
    reset(V_QUICK, SY_M_LAYER, 0); fv.ed = 1;
    elite_patch_press(0); elite_patch_poll(0); assert(fv_homes == 1 && homes == 1);
    /* shift_restarts: a consumed OCT press starts its own SHIFT / OCT+ clock (no instant SHIFT after a switch) */
    reset(V_ELITE, SY_M_LAYER, 1); elite_patch_press(0);
    elite_part_combo(B_OCTDN); assert(ui.shift_t == 2000);
    elite_part_combo(B_OCTUP); assert(ui.up_t == 2000);
    /* oct_up_held_first: OCT+ already down as PATCH arms, its release moves no octave */
    reset(V_ELITE, SY_M_LAYER, 1); elite_patch_press(1u << B_OCTUP);
    assert(ui.up_used == 1); elite_part_combo(B_OCTDN); assert(ed_part == 0);
    /* other_button_keeps_its_page: another button while PATCH is held, no HOME on the release */
    reset(V_ELITE, SY_M_LAYER, 0); elite_patch_press(0); elite_patch_other();
    elite_patch_poll(0); assert(homes == 0);
    elite_patch_other(); elite_patch_poll(0); assert(homes == 0);   /* (not armed: nothing) */
    puts("PASS: PATCH tap on release, PATCH+OCT part switch, SINGLE, SEQ pages");
}
"""

with TemporaryDirectory() as work:
    code = Path(work) / "elite_partsw_test.c"
    binary = Path(work) / ("elite_partsw_test.exe" if os.name == "nt" else "elite_partsw_test")
    code.write_text(host, encoding="utf-8")
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Wall", "-Werror", str(code), "-o", str(binary)],
                   check=True)
    subprocess.run([str(binary)], check=True)

app = (FM1 / "app.c").read_text(encoding="utf-8")
assert '#include "elite_partsw.c"' in app, "unit included"
smk = app[app.index("if (k == B_HOME && !shift) {"):][:200]
assert "elite_patch_press(btn);" in smk and "qa_go(0)" not in smk, "PATCH deferred to its release"
assert re.search(r"\(k == B_OCTDN \|\| k == B_OCTUP\) && elite_part_combo\(k\)", app), "OCT taken while PATCH held"
assert "elite_patch_poll(btn);" in app, "PATCH release handled"
prof = app[app.index("HOME held 0.4 s: the profile line"):]
prof = prof[:prof.index("prof_shown = (uint8_t)") + 120]
assert "elite_patch_combo_held" not in unit, "no unused helper"
assert "elite_patch_press(btn);" in app and re.search(r"k != B_HOME && k != B_OCTDN && k != B_OCTUP\) elite_patch_other\(\)", app), "other buttons disarm HOME"
assert "!elite_patch_down" in prof, "no profile line while PATCH is the part switch's shift"
print("PASS: app.c wiring")
