# Elite part switch (PATCH + OCT−/+) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** On the SMK-37 Elite, holding PATCH and pressing OCT− / OCT+ selects part A / B without leaving the current page; a plain PATCH tap goes HOME on release.

**Architecture:** A small, self-contained unit `elite_partsw.c` (included by `app.c` like `elite_glo.c` and `elite_panel.c`) holds the PATCH-held state and the decisions. `input()` in `app.c` calls three hooks from it; nothing else changes. A Python host test compiles the unit against stubs, following `tools/perf/host/test_elite_glo.py`.

**Tech Stack:** C11 firmware (JieLi AC79 toolchain for the device build), Python 3 + host `cc` for the unit test.

**Spec:** `docs/superpowers/specs/2026-12-02-elite-part-switch-design.md`

## Global Constraints

- Everything new sits behind `#if FM1_BOARD_SMK37`; FM-1 builds compile and behave exactly as before.
- OCT− held, then PATCH = undo (`home_undo`) — unchanged. OCT− + OCT+ without PATCH = panic — unchanged.
- In GLO (`ui.view == V_ELITE_GLO || elite_glo_nested()`) PATCH stays "back" on press (existing block at `app.c` `if (ui.view == V_ELITE_GLO || elite_glo_nested())`).
- SINGLE: reuse `part_edit(1)`'s own message ("Part B" / "MULTI OFF"); no new text.
- **Do not commit.** `app.c` and `elite_panel.c` carry uncommitted GLO-pads work from another session. Leave all changes in the working tree and ask the user before any commit.

## Review Focus

1. OCT− and OCT+ both pressed while PATCH is held: expect two part switches, never a panic and never an octave change. Test: `combo_both_octs` (Task 1).
2. OCT− still held after PATCH is released: OCT− release must not shift the octave. Covered by `shift_used = 1` assertion in `combo_a` (Task 1).
3. PATCH pressed with OCT− already held: must stay undo and must not arm the combo. Test: `shift_first_is_not_armed` (Task 1).
4. PATCH held long during a switch: the profile line (`prof_shown`, 0.4 s) must not appear. Source check in Task 2 Step 1.
5. PATCH pressed on a SEQ or DRUM page and OCT pressed: no part change, no octave/block move. Test: `seq_page_ignored` (Task 1).

---

### Task 1: The part-switch unit and its host test

**Files:**
- Create: `firmware/cleaner/fm1/elite_partsw.c`
- Test: `firmware/cleaner/tools/perf/host/test_elite_partsw.py`

**Interfaces:**
- Consumes (from `app.c`, already defined before the include point): `ui.view`, `ui.shift_used`, `ui.up_used`, `ui.d_rows`, `ui.d_lcd`, `ui.plist_until`, `fv.ed`, `ed_part`, `part_edit(uint32_t)`, `fv_home()`, `overlay_off()`, `qa_go(uint32_t)`, `app_say(const char *, const char *)`, `B_HOME`, `B_OCTDN`, `B_OCTUP`, `V_SEQ`, `V_DRUM`.
- Produces:
  - `static void elite_patch_press(void)` — PATCH newly down (caller has checked: not shift, not GLO). Arms: down = 1, used = 0.
  - `static int elite_part_combo(uint32_t k)` — `k` is `B_OCTDN` or `B_OCTUP` newly down. Returns 1 if consumed (PATCH armed), else 0.
  - `static void elite_patch_poll(uint32_t btn)` — once per `input()` after the button loop; on PATCH release: if not used, `elite_patch_home()`; then disarm.
  - `static int elite_patch_combo_held(void)` — 1 while PATCH is down and a switch happened in this hold.
  - `static void elite_patch_home(void)` — exactly the current Elite PATCH body: `if (fv.ed) fv_home(); overlay_off(); qa_go(0); ui.plist_until = 0;`

- [ ] **Step 1: Write the failing test** `test_elite_partsw.py`

Same shape as `test_elite_glo.py`: read `elite_partsw.c`, prepend stubs, compile with `$CC -std=c11 -O2`, run. Stubs: `enum { B_HOME = 6, B_OCTDN = 12, B_OCTUP = 13 }; enum { V_QUICK, V_ELITE, V_SEQ, V_DRUM }; enum { SY_M_SINGLE, SY_M_LAYER };` a `ui` struct with the fields above, `fv.ed`, `set.mx_mode`, `ed_part`; `part_edit(p)` sets `ed_part = p` unless `p && set.mx_mode == SY_M_SINGLE` (then counts a message); counters `homes`, `fv_homes`, `says`. Test cases in `main()` (each resets state):

```c
/* tap_goes_home_on_release */
ui.view = V_ELITE; elite_patch_press(); assert(homes == 0);
elite_patch_poll(1u << B_HOME); assert(homes == 0);
elite_patch_poll(0); assert(homes == 1 && ui.view == V_QUICK);
/* combo_b: page kept, no home, octave untouched */
ui.view = V_ELITE; set.mx_mode = SY_M_LAYER; elite_patch_press();
assert(elite_part_combo(B_OCTUP) == 1 && ed_part == 1 && ui.up_used == 1 && ui.view == V_ELITE);
assert(elite_patch_combo_held()); elite_patch_poll(0); assert(homes == 0 && !elite_patch_combo_held());
/* combo_a */
ed_part = 1; elite_patch_press(); assert(elite_part_combo(B_OCTDN) == 1 && ed_part == 0 && ui.shift_used == 1);
/* combo_both_octs */
elite_patch_press(); elite_part_combo(B_OCTUP); elite_part_combo(B_OCTDN);
assert(ed_part == 0 && ui.shift_used == 1 && ui.up_used == 1); elite_patch_poll(0); assert(homes == 0);
/* single_has_no_b */
set.mx_mode = SY_M_SINGLE; ed_part = 0; elite_patch_press();
assert(elite_part_combo(B_OCTUP) == 1 && ed_part == 0 && single_msgs == 1); elite_patch_poll(0); assert(homes == 0);
/* not_armed_passes_through */
assert(elite_part_combo(B_OCTUP) == 0 && elite_part_combo(B_OCTDN) == 0);
/* shift_first_is_not_armed: caller does not call elite_patch_press with shift; OCT then not consumed */
assert(elite_part_combo(B_OCTDN) == 0);
/* seq_page_ignored */
set.mx_mode = SY_M_LAYER; ed_part = 0; ui.view = V_SEQ; elite_patch_press();
assert(elite_part_combo(B_OCTUP) == 1 && ed_part == 0 && ui.up_used == 1); elite_patch_poll(0); assert(homes == 0);
/* favorites editor closed on a plain tap, as today */
ui.view = V_QUICK; fv.ed = 1; elite_patch_press(); elite_patch_poll(0); assert(fv_homes == 1 && homes == 1);
puts("PASS: PATCH tap on release, PATCH+OCT part switch, SINGLE, SEQ pages");
```

- [ ] **Step 2: Run it to see it fail**

Run (from `firmware/cleaner/tools/perf/host`): `python3 test_elite_partsw.py`
Expected: FAIL — `FileNotFoundError` for `elite_partsw.c`.

- [ ] **Step 3: Implement `elite_partsw.c`**

GPL-3.0-only SPDX header like `elite_panel.c`. Two file-scope `static uint8_t elite_patch_down, elite_patch_used;`. Behaviour of `elite_part_combo(k)` when armed: set `ui.shift_used = 1` for `B_OCTDN` or `ui.up_used = 1` for `B_OCTUP`; set `elite_patch_used = 1`; if `ui.view` is `V_SEQ` or `V_DRUM` return 1 without switching; otherwise `want = k == B_OCTUP`, `part_edit(want)`, and if `ed_part == want` then `app_say("PART", want ? "B" : "A")`; set `ui.d_rows = ui.d_lcd = 1`; return 1.

- [ ] **Step 4: Run the test to see it pass**

Run: `python3 test_elite_partsw.py`
Expected: `PASS: PATCH tap on release, PATCH+OCT part switch, SINGLE, SEQ pages`

- [ ] **Step 5: No commit** (see Global Constraints). Note the two new files for the user.

---

### Task 2: Wire the unit into `input()` and silence the profile line

**Files:**
- Modify: `firmware/cleaner/fm1/app.c` — include point next to `#include "elite_panel.c"` (~line 14144); the Elite PATCH block in `input()` (`if (k == B_HOME && !shift) { if (fv.ed) fv_home(); overlay_off(); qa_go(0); ...`, ~line 14237); the button loop before `} else if (k == B_OCTDN || k == B_OCTUP) {` ; after the button loop next to the `home_tap` release check (~line 14378); the profile block `HOME held 0.4 s: the profile line` (~line 15754).
- Test: `firmware/cleaner/tools/perf/host/test_elite_partsw.py` (extend)

**Interfaces:**
- Consumes: Task 1's five functions.
- Produces: nothing new.

- [ ] **Step 1: Add source checks to the test (failing)**

Append to `test_elite_partsw.py`, reading `app.c`:

```python
assert '#include "elite_partsw.c"' in app
smk = app[app.index("if (k == B_HOME && !shift) {"):][:300]
assert "elite_patch_press();" in smk and "qa_go(0)" not in smk
assert re.search(r"\(k == B_OCTDN \|\| k == B_OCTUP\) && elite_part_combo\(k\)", app)
assert "elite_patch_poll(btn);" in app
assert "elite_patch_combo_held()" in app[app.index("HOME held 0.4 s"):app.index("prof_shown = (uint8_t)") + 80]
print("PASS: app.c wiring")
```

Run: `python3 test_elite_partsw.py` — Expected: FAIL on the first assert.

- [ ] **Step 2: Wire it**

All inside `#if FM1_BOARD_SMK37` guards:
1. `#include "elite_partsw.c"` directly after `#include "elite_panel.c"`.
2. Elite PATCH block: replace its body with `elite_patch_press(); continue;` (the moved body now lives in `elite_patch_home()`).
3. Directly after that block, still in the SMK37 section: `if ((k == B_OCTDN || k == B_OCTUP) && elite_part_combo(k)) continue;`
4. After the button loop (beside the `home_tap` check): `elite_patch_poll(btn);`
5. Profile block: make `prof_shown` stay 0 while `elite_patch_combo_held()` (e.g. `&& !elite_patch_combo_held()` in the `prof_shown = (uint8_t)(now - home_t >= 400u)` expression).
`HYB_BENCH` (3 s hold) is not in release builds; leave it.

- [ ] **Step 3: Run the tests**

Run: `python3 test_elite_partsw.py && python3 test_elite_glo.py`
Expected: both PASS lines, including `PASS: app.c wiring`.

- [ ] **Step 4: FM-1 build unaffected**

Run the existing FM-1 host simulator build: `sh mk.sh multi` (from `tools/perf/host`, needs `fm1-base` checkout / `FM1_BASE`), then `sh tests/run.sh` if it builds.
Expected: builds without new errors or warnings; the scripts' results unchanged from before the change. If the environment lacks `fm1-base`, say so and skip — do not claim it passed.

- [ ] **Step 5: Elite device build**

Run: `firmware/ports/smk37-elite/build.sh <fm1-base checkout>` with `AC79_SDK` and `JIELI_TOOLCHAIN` set.
Expected: package `InfeKt-SMK37-Elite-<version>-usb.fwsc` built and `stack_check.py` passes. If the toolchain is not present, report that and stop here.

- [ ] **Step 6: No commit** — hand the diff to the user.

---

### Task 3: On-device check (user, with the built package)

- [ ] LAYER mode, FX page, part A: hold PATCH, press OCT+ → screen green, "PART B", still on FX; release both → still FX, octave unchanged.
- [ ] Same with OCT− → back to A.
- [ ] Quick tap on PATCH from FX → HOME (slightly later than before, on release).
- [ ] OCT− held, then PATCH → undo, as before.
- [ ] SINGLE: PATCH + OCT+ → "Part B / MULTI OFF", stays A.
- [ ] Hold PATCH > 0.5 s with a switch → no profile line.
