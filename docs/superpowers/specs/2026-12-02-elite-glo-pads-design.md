# Elite: GLO bedienen met pads en knoppen (ontwerp B)

Status: ontwerp, nog niet gebouwd · 2026-12-02 · branch `smk37-elite`

## Waarom

Op de SMK-37 Elite voelt GLO (de globale instellingen) anders aan dan de rest van het
instrument. De andere Elite-pagina's (FX, ENV, LFO, ARP) tonen twee rijen van vier
instellingen. K1–K8 veranderen die direct, en met ◀ ▶ of nog een druk op de menuknop ga je
naar de volgende pagina (`elite_panel.c`: `elite_edit_current`, `elite_edit_knobs`). GLO is
nog de lijst van de FM-1 met submenu's, tot drie lagen diep. Je bedient die met
SELECT, REC en HOME, en de knoppen doen er niets. De gebruiker wil dat GLO werkt zoals de
rest, met de 16 pads als navigatie.

## Doelen

- In GLO doen **K1–K8 direct de waarden**, op pagina's van twee rijen van vier, net als op
  FX, ENV en LFO.
- **De 16 RGB-pads zijn de navigatie.**
  - Onderste rij: het onderdeel (MIDI, MULTI, ...).
  - Bovenste rij: ▲ ▼ ENTER TERUG, elk met een eigen kleur.
- Je komt bij elke instelling die nu in GLO staat, en niets werkt anders dan nu.

## Niet-doelen

- De FM-1-builds veranderen niet. Alles zit achter `#if FM1_BOARD_SMK37`.
- Geen nieuwe instellingen en geen gedrag van instellingen anders.
- De opbouw van `settings_t` en het opslaan blijven gelijk (`glo_touch`, SAVE via `sv_page`).

## Anti-doelen (dan is het mislukt, ook als het technisch werkt)

- Een instelling die nu bereikbaar is, is dat niet meer.
- Pads in andere schermen (HOME: performances, SEQ: stappen) gaan anders werken.
- Een knopdraai in GLO verandert per ongeluk een patchparameter. De HOME-toewijzing van
  K1–K8 mag in GLO niet meelopen.
- Een actie met gevolgen (PANIC, RESET in CALIBRATE, RESET ALL in MIDI CC) gebeurt al bij
  een knopdraai. Acties gaan alleen via ENTER.

## Aanpakken die zijn overwogen

| | Aanpak | Afweging |
|---|---|---|
| A | Alleen vier pads (▲ ▼ ENTER TERUG) op de bestaande lijst | Klein werk, maar GLO blijft een lijst en voelt nog steeds anders |
| **B** | **Pads als menu, K1–K8 voor de waarden, pagina's van 8** | **Gekozen.** Sluit aan op FX/ENV/LFO. Meeste werk: alle instellingen opnieuw indelen |
| C | Vier pads, plus K1 voor de waarde van de regel onder de cursor | Middenweg, maar het blijft een lijst |

De gebruiker koos B.

## Hoe het nu werkt (voor de bouwer)

- **De Elite-build** is `--no-ble`. Daardoor gelden `HYB_MULTI` en `HYB_VELO`
  (`fm1.toml` `no_ble_cflags`, `app.c:1257`), en dus de indeling "USB build with two
  parts" (`app.c` rond `GLO_PAGE`, de `#elif defined(HYB_MULTI)`-tak). Er is geen
  Bluetooth-pagina.
- **Knoppen op de Elite** (`PANEL_DEFAULT` in `ports/smk37-elite/platform.patch`):

  | Elite-knop | Rol in de code |
  |---|---|
  | GLOBE | `B_GLO` |
  | PATCH | `B_HOME` |
  | BT | `B_SAVE` |
  | PARA | `B_EDIT` |
  | SEQ REC | `B_REC` |
  | KNOB BANK, FADER BANK, ◀ ▶ | `SB_*` (`plat_smk_buttons`) |

- **Pads:**
  - `plat_smk_pad_hits(&held)` levert de aanslagen.
  - `plat_smk_pad_rgb(p, 0xRRGGBB)` zet de kleur. Pad 0–7 is de bovenste rij van links naar
    rechts, 8–15 de onderste.
  - Alle pad-afhandeling zit in `elite_panel()`. In GLO doen de pads nu niets.
  - Niet gecontroleerd: of de bitnummers van `plat_smk_pad_hits` dezelfde padvolgorde
    hebben als `plat_smk_pad_rgb`. Controleer dat eerst; in SEQ lijkt het te kloppen.
- **Elke GLO-waarde heeft al één interface:**
  - `gv_n(g)`, `gv_get(g)`, `gv_set(g, i)` en `gv_text(g, i, t)` voor de waarden met een
    lijst (`glo_value(g)`).
  - `glo_val(g, v)` geeft de korte tekst voor in de lijst.
  - Aan/uit-schakelaars en acties staan als losse takken in `glo_rec()`.
- **Bestaande schermen die blijven zoals ze zijn:**
  - het MIDI CC-overzicht (`ui.gch == G_CC`, `cm_*`)
  - CALIBRATE (`GP_VCAL`, `vg_rec`)
  - de DRUM KIT-pagina (`kit_open`)
  - SAVE in GLO (`sv_page`)

## Het ontwerp

### Pads

```
pad:   0     1     2       3      4    5    6    7
boven: [▲]  [▼]  [ENTER] [TERUG] [ ]  [ ]  [ ]  [SAVE]

pad:   8      9      10     11    12     13    14       15
onder: [ALG] [MIDI] [MULTI] [AUDIO] [SEQ] [VELO] [KIT] [ABOUT]
```

| Pad | Kleur | Werking |
|---|---|---|
| ▲ ▼ | blauw | cursor naar de vorige of volgende instelling op de pagina (leesvolgorde K1→K8); aan de rand naar de vorige of volgende pagina |
| ENTER | groen | schakelaar onder de cursor: omzetten; actie: uitvoeren of openen; gewone waarde: niets |
| TERUG | rood | uit een geopend scherm (MIDI CC, CALIBRATE, KIT) terug naar de pagina; op een pagina: GLO uit, terug naar HOME (zoals `glo_up` op `GP_TOP`) |
| SAVE | amber als er iets niet bewaard is, anders zwak | zelfde als de SAVE-knop (BT) in GLO: `sv_page()` |
| onderdelen | zwak wit; het actieve fel in zijn eigen kleur | springt naar pagina 1 van dat onderdeel |
| 4–6 | uit | vrij |

### Andere bediening in GLO

- **K1–K8:** de waarde van de cel eronder. Een draai zet ook de cursor op die cel.
- **◀ ▶:** vorige of volgende pagina binnen het onderdeel (zoals `elite_edit_step`).
- **GLOBE:** buiten GLO opent hij GLO op het onderdeel van de vorige keer. In GLO gaat hij
  naar de volgende pagina, net als FX en de andere menuknoppen.
- **PATCH (HOME) en SEQ REC:** blijven werken als TERUG en ENTER, zodat oude gewoontes niet
  breken.

### Wat een knopdraai doet

| Soort instelling | Bij een draai |
|---|---|
| Waarde met lijst (`glo_value(g)`) | `gv_set(g, clamp(gv_get(g) + stappen, 0, gv_n(g) - 1))`, zoals `glo_select` nu |
| Schakelaar | rechtsom = aan, linksom = uit. De omzet-logica uit de takken van `glo_rec` halen in een eigen `glo_toggle(g, aan)`, die `glo_rec` en de knop allebei gebruiken. KEY LIGHTS heeft drie standen (ON, NIGHT, OFF): stap erdoorheen |
| Actie | niets. De cel toont "ENTER" |
| Tekst (ABOUT) | niets |

### Pagina's

Twee rijen van vier per pagina: K1–K4 boven, K5–K8 onder. Tussen haakjes de `G_*`-naam.
"⏎" betekent een actie of geopend scherm via ENTER.

**ALG (algemeen)**
- p1: TRANSPOSE (`G_TR`) · KEY LIGHTS (`G_KEYL`) · AUTO SAVE (`G_ASAVE`)

**MIDI**
- p1: A IN (`G_CH`) · A OUT (`G_OCH`) · B IN (`G_MCHB`) · B OUT (`G_BOUT`) | DRUM CH
  (`G_DRCH`) · THRU (`G_THRU`) · CC 7 VOL (`G_VCC`) · CLK LOCK (`G_CLKL`)
- p2: CLOCK (`G_CLK`) · CLK SRC (`G_CSRC`) · CLK OFFS (`G_CLKO`) · OUT PORTS (`G_OTO`) | IN
  USB (`G_IUSB`) · IN TRS (`G_ITRS`) · MIDI CC ⏎ (`G_CC`) · PANIC ⏎ (`G_PANIC`)

**MULTI**
- p1: MODE (`G_MMODE`) · EDIT (`G_MEDIT`) · SPLIT (`G_MSPLIT`) · ALLOC (`G_MDYN`) | VOICES
  (`G_MVOI`) · B SEND (`G_MSEND`) · VOL A (`G_MVOA`) · VOL B (`G_MVOB`)
- p2: VOL A CC (`G_MVCA`) · VOL B CC (`G_MVCB`)

**AUDIO**
- p1: LATENCY (`G_LAT`) · MAX VOICES (`G_MAXV`) · UNI SINGLE (`G_UNI`) · UNI MULTI (`G_UNIL`)
  | MONO UNI (`G_UNIM`) · UNI AUTO (`G_UAUTO`) · STEAL (`G_STEAL`) · SYNTH VOL (`G_VOL`)
- p2: ENGINE (`G_ENG`) · REVERB (`G_RVQ`) · OSC (`G_OSC`) · FILT KNOBS (`G_FLT`)

**SEQ**
- p1: PATCH ARP (`G_SPARP`) · KEY LATCH (`G_SKLAT`) · REC QUANT (`G_SRQ`) · PRECOUNT
  (`G_SPCNT`) | BASE A (`G_SBASE`) · BASE B (`G_SBASEB`) · DRUM OUT (`G_SDOUT`)

**VELO**
- p1: VELOCITY (`G_VON`) · FIXED (`G_VFIX`) · CURVE (`G_VCRV`) · SENS (`G_VSENS`) | DRUM ACC
  (`G_VDRUM`) · CALIBRATE ⏎ (`GP_VCAL`)

**KIT**
- De pad opent direct de bestaande DRUM KIT-pagina (`kit_open`). Met TERUG ga je terug naar GLO.

**ABOUT**
- Een tekstpagina met de regels van `GP_ABOUT` (`G_VER` t/m `G_TRSD`), met `about_diag`
  zoals nu. De knoppen doen niets.

Kloppen de lijsten niet meer met `GLO_PAGE` op het moment van bouwen, dan geldt `GLO_PAGE`.
De regel is: elk item van de `HYB_MULTI`-USB-indeling komt precies één keer terug, behalve
`G_BACK` en de items die alleen een submenu openen (`G_MIDI`, `G_INP`, `G_OUT`, `G_CLKP`,
`G_ACH`, `G_BCH`, `G_MULTI`, `G_AUDIO`, `G_SEQ`, `G_VELO`, `G_ABOUT`). Een build-time check
(`_Static_assert` of een host-test) die dit afdwingt is welkom.

### Scherm

Gebruik dezelfde indeling als `V_ELITE`: een titel met onderdeel en pagina
("MIDI 1/2"), daaronder twee rijen van vier cellen. Elke cel heeft een korte naam (maximaal
8 tekens, zie de pagina's hierboven) en de waarde uit `gv_text` of `glo_val`.

- De cel onder de cursor licht op, zoals `lit.it` nu de actieve rij aangeeft.
- De onderste regel van het LCD toont de volledige naam en waarde van de cursorcel,
  zoals `glo` nu doet.
- Instellingen die nu gedimd zijn (bijvoorbeeld B IN in SINGLE) blijven gedimd.

## Wat de bouwer zelf mag invullen

- De precieze kleurwaarden. Houd de helderheid in de buurt van wat `elite_panel()` nu
  gebruikt (`0x008040`, `0x000608`), want de pads zijn fel.
- Hoe de cursor eruitziet en hoe de cellen getekend worden. Dat kan een nieuwe tekenfunctie
  zijn, want GLO-items zijn geen `u_param_t` van `U_ROW`.
- Of dit een nieuw view wordt (bijvoorbeeld `V_ELITE_GLO`) of `V_GLO` met een
  Elite-tak. Waarschijnlijk is een nieuw view schoner, omdat `glo_rec`, `glo_up` en
  `glo_select` voor de FM-1 blijven bestaan.
- Of GLOBE het laatste onderdeel onthoudt na een herstart. Voorstel: alleen in RAM.

## Beslissingen die ik (Claude) heb genomen, graag nalezen

1. ▲ ▼ bewegen een **cursor** over de cellen en wisselen niet direct van pagina. De cursor
   is nodig voor ENTER op acties en voor de volledige naam onderaan. Paginawissel doen
   ◀ ▶.
2. Er komt een onderdeel **ALG** voor TRANSPOSE, KEY LIGHTS en AUTO SAVE, die nu los
   bovenaan GLO staan.
3. Er is **geen BT-onderdeel**: de Elite-build heeft geen Bluetooth. In mijn eerdere schets
   stond er wel een.
4. Pads 4–6 blijven uit. Ruimte voor later.
5. Schakelaars gaan met de knop (rechtsom aan) **en** met ENTER.
6. PATCH en SEQ REC blijven ook werken als TERUG en ENTER.

## Testen

- Host-build met `tools/perf/host`: een host-test die door alle pagina's stapt, elke cel
  één stap draait en controleert dat `gv_get` of de schakelaar meeverandert en daarna
  terugdraait.
- De dekkingscontrole hierboven: elk GLO-item precies één keer.
- Op het apparaat:
  - pads en kleuren
  - geen pad-effect op HOME of SEQ na het verlaten van GLO
  - SAVE-pad bewaart, en de instellingen blijven na een herstart
  - PANIC alleen via ENTER
  - RAM- en flashruimte binnen de grenzen (`build.sh`: `ram_text_kb=92`, `stack_check.py`)
