/* SPDX-License-Identifier: GPL-3.0-only */
/* Included by app.c, in the main loop. PATCH held + OCT- / OCT+ picks part A / B
 * and keeps the page; a PATCH press on its own goes HOME when it is let go. */
static uint8_t elite_patch_down, elite_patch_used;

/* What a plain PATCH press did before: HOME, the favorites editor closed. */
static void elite_patch_home(void)
{
    if (fv.ed) fv_home();
    overlay_off();
    qa_go(0);
    ui.plist_until = 0;
}

/* PATCH newly down (the caller has checked: not shifted, not in GLO); btn the
 * buttons held. OCT+ already down: its release moves no octave now. */
static void elite_patch_press(uint32_t btn)
{
    elite_patch_down = 1;
    elite_patch_used = 0;
    if (btn >> B_OCTUP & 1u) ui.up_used = 1;
}

/* Another button newly down while PATCH is held: its page stays, no HOME on
 * PATCH's release. */
static void elite_patch_other(void)
{
    if (elite_patch_down) elite_patch_used = 1;
}

/* OCT- / OCT+ newly down: 1 when PATCH is held and the press is taken. The
 * button counts as used, so its release moves no octave. SEQ and DRUM pages
 * take no switch: the octave buttons move their blocks there. */
static int elite_part_combo(uint32_t k)
{
    if (!elite_patch_down) return 0;
    if (k == B_OCTDN) { ui.shift_used = 1; ui.shift_t = plat_ms(); }   /* (its own clock: SHIFT only */
    else { ui.up_used = 1; ui.up_t = plat_ms(); }                        /* after a hold of its own) */
    elite_patch_used = 1;
    if (ui.view == V_SEQ || ui.view == V_DRUM) return 1;
    const uint32_t want = k == B_OCTUP;
    part_edit(want);                    /* (SINGLE: part B refused, its own message) */
    if (ed_part == want) app_say("PART", want ? "B" : "A");
    ui.d_rows = ui.d_lcd = 1;
    return 1;
}

/* Once per input(), after the buttons: PATCH let go, HOME unless it switched. */
static void elite_patch_poll(uint32_t btn)
{
    if (!elite_patch_down || (btn >> B_HOME & 1u)) return;
    if (!elite_patch_used) elite_patch_home();
    elite_patch_down = elite_patch_used = 0;
}
