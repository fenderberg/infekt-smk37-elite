# Elite: part A/B wisselen met PATCH + OCT−/+

Status: ontwerp goedgekeurd · 2026-12-02 · branch `smk37-elite` · kleine wijziging

## Waarom

De gebruiker wil sneller tussen part A en B wisselen, vooral tijdens het bewerken, en daarbij
op de pagina blijven waar hij is (FX, LFO, ENV, ...). Op de Elite kan dat nu alleen via
SHIFT + toets A#4/F#5 (FM-1-indeling, onhandig op de SMK) of GLO › MULTI › EDIT. De
FM-1-tik op HOME wisselt op de Elite niet: de Elite-tak in `input()` (`app.c`, `k == B_HOME
&& !shift`) springt bij het indrukken al naar HOME en komt nooit bij de `home_tap`-regel.

## Doel

- PATCH vasthouden + OCT− = part A, PATCH vasthouden + OCT+ = part B, op elke pagina, zonder de
  pagina te verlaten.

## Niet-doelen / anti-doelen

- FM-1-builds veranderen niet (alles achter `#if FM1_BOARD_SMK37`).
- OCT− dan PATCH blijft undo (`home_undo`); OCT− + OCT+ blijft panic.
- PATCH in GLO (`V_ELITE_GLO`, `elite_glo_nested()`) blijft "terug" bij het indrukken.
- Mislukt als: het octaaf meeschuift na een wissel, een gewone PATCH-tik niet meer naar HOME gaat,
  of de diagnoseregel / benchmark van een lang vastgehouden PATCH afgaat tijdens een wissel.

## Aanpakken

| Aanpak | Afweging |
|---|---|
| **PATCH handelt af bij loslaten; combinatie tijdens vasthouden (gekozen)** | Blijft op de pagina. Een korte PATCH-tik reageert een fractie later |
| Combinatie, maar PATCH springt bij indrukken naar HOME | Kleiner, maar je verliest je pagina. Afgewezen door de gebruiker |

## Ontwerp

- **PATCH indrukken** (Elite, niet in GLO, OCT− niet vast): nog niets uitvoeren. Onthoud
  `elite_patch_down = 1`, `elite_patch_used = 0`.
- **OCT− of OCT+ indrukken terwijl PATCH vast is**:
  - `part_edit(0)` resp. `part_edit(1)`; `elite_patch_used = 1`;
  - markeer de OCT-knop als gebruikt (`ui.shift_used` / `ui.up_used = 1`) zodat het octaaf bij
    loslaten niet verschuift, en sla de gewone OCT-afhandeling (shift_t / oc_pair) over;
  - meld kort `app_say("PART", "A")` / `("PART", "B")`;
  - SINGLE (`set.mx_mode == SY_M_SINGLE`) met OCT+: geen wissel; `part_edit(1)` meldt dat zelf al
    ("Part B" / "MULTI OFF"), die bestaande melding wordt hergebruikt.
- **PATCH loslaten**: als `!elite_patch_used`, voer uit wat nu bij het indrukken gebeurt
  (`fv.ed → fv_home()`, `overlay_off()`, `qa_go(0)`, `ui.plist_until = 0`). Daarna beide vlaggen
  wissen.
- **Lang vasthouden**: de diagnoseregel na 0,4 s (`prof_shown`-blok) en de benchmark na 3 s
  (`BENCH`-blok, controleer of die in release-builds meedraait) niet starten als
  `elite_patch_used`.
- **SEQ/DRUM-pagina's** (OCT−/+ verschuiven daar blokken): de combinatie wint van het
  blokverschuiven. Wissel naar de sequencer van die part als dat via het bestaande `sq_button`-pad
  eenvoudig gaat; anders daar niets doen. Keuze van de bouwer, noteer welke.
- **Paginaweergave na de wissel**: `part_edit` wisselt de buffers en de kleuren; zorg dat de
  huidige pagina opnieuw getekend wordt (`ui.d_rows = ui.d_lcd = 1`), ook `V_ELITE`.

## Testen

- Host (`tools/perf/host`): PATCH↓ OCT+↓ OCT+↑ PATCH↑ op een FX-pagina in LAYER → `ed_part == 1`,
  view ongewijzigd, `set.oct` ongewijzigd. Zelfde met OCT− → part 0.
- PATCH↓ PATCH↑ → HOME (zoals nu).
- OCT−↓ PATCH↓ → undo (zoals nu).
- SINGLE + combinatie OCT+ → `ed_part == 0`, melding.
- Op het apparaat: gevoel van de PATCH-tik, geen octaafsprong, diagnoseregel niet zichtbaar.
