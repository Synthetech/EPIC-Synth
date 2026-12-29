# EPIC2 Future Features & To-Do

## FM-1 Onboard Key Velocity & Aftertouch (Velo-style Matrix Sensing)
- **Status:** Planned (Future)
- **Reference:** `charlesvestal/fm1-velocity` (Velo) / `Quixotic7/ChoralRootFM1`
- **How it works on FM-1 hardware:**
  - Key-matrix row lines **PA7** and **PA8** share **SARADC channels 0 and 1** (covering 20 of 27 keys, `F3`–`C5`).
  - Interleave ADC sampling with a weak internal GPIO "DRIVE" pulse between matrix scan ticks to overcome the diode forward-voltage drop and measure carbon-pill resistance drop.
  - Top 7 keys (`C#5`–`G5`) sit on **PA6** (no ADC channel): cannot do aftertouch; use fixed velocity or alternate timing/probing.
- **Integration Phases:**
  1. **Onboard Key Velocity (`app/board/fm1_input.h`, `device.c`, `panel.c`):**
     - Extract `0–127` velocity from the initial post-landing resistance drop and pass it into `audio_note_on(note, velocity)` (EPIC2 already has Amp Velocity and Filter Velocity controls).
     - Add optional Key Touch curve / enable toggle in settings.
  2. **Polyphonic / Channel Aftertouch (Blocked on Mod Matrix):**
     - Currently EPIC2 only has velocity controls—there are no aftertouch controls or modulation matrix yet.
     - Prerequisite: Implement modulation matrix / aftertouch target routing in the synth engine, OLED UI, and Web Editor before wiring continuous key-pressure readings.

## Sequencer OLED Beat-Chop Display Sync
- **Status:** Done (`v2.539` — `render_seq_grid()` highlights steps using `seq_beat_loop_to_mask(seq_beat_loop)`)

## Classic PARA Mode: RETRIG vs SUB OCT Conflict
- **Status:** Done (`v2.450` — Classic `SUB` tab Knob 2 is `SQR-1`/`SQR-2`/`TRI-1`/`TRI-2` (`sub_wave` + `sub_oct`), Knob 3 is `RETRIG`, Knob 4 is `POLY`/`PARA`; `MONO` moved to `SELECT` knob)

## Top-Right Voice Tracker (Header)
- **Status:** Done (pips in top-right header of `ENV` and `EDIT` pages, growing right-to-left from `x=231`, `0x4A49` idle / `0x2FE6` green / `0xFFE0` yellow 1-left / `0xF228` red full)

## Encoder Speed Control (0–127 Parameters)
- **Status:** Done (`v2.444` — `enc_accel_delta()` in `app/bpsynth/bpsynth_ui.c`: slow `> 45 ms` = step `1`, fast `<= 45 ms` = step `4`)

## First-Detent Focus Preview Check (No Value Change on Screen Switch)
- **Status:** Done (`v2.450` — `GLIDE`/`DETUNE` in `SUPER OSC` and `OSC 1`/`OSC 2`/`GLIDE` in `CLASSIC` switch focal view on first detent without modifying value)

## OLED UI Legibility Overhaul
- **Status:** In Progress (`EDIT`, `FILTER`, `ENV`, `LFO`, `FX`, `ARP`, `SEQ`, `GATER`, `HOME` Browser, and `SAVE` complete; `GLOBAL` settings page remaining)
- **Goal:** Overhaul all OLED pages in `app/bpsynth/bpsynth_ui.c` with larger, more legible typography and layouts, removing redundant bottom hint text to reclaim screen space, and include the **top-right Voice Tracker pips** on every updated page (and trigger `bpsynth_ui_needs_redraw` for them across all pages).

## Polyphonic Glide Mode (Global Settings)
- **Status:** Planned (Future)
- **Goal:** Add a Global setting (in `HOME` / Global Settings) for Polyphonic Glide behavior in `app/bpsynth/audio_engine.c` (`last_played_note` vs Per-Voice previous pitch vs Fingered/Legato-only glide) so chord playing doesn't jump unpredictably from the last struck note across octaves.

## Old `.fwsc` Build Cleanup
- **Status:** Planned (Maintenance)
- **Goal:** Remove older untracked `.fwsc` firmware binaries in `c:\SYNTH_CODE\EPIC2\` and `c:\SYNTH_CODE\EPIC2\tools\` (keeping `FM-1_015.fwsc` for the V15 Flash Reset Protocol).

## Filter Velocity (`flt_vel`) UI Control
- **Status:** Done (`v2.571` — `ENV -> FILTER` `SELECT` controls `flt_vel` (`VEL:xx` badge), and `ALGO` on `ENV` controls `LEGATO/RET` (`AMP`), `FLT EG DEPTH` (`FILTER`), and `PITCH EG DEPTH` (`PITCH`))

## Dual Preset "Performance" Mode (Layer & Split)
- **Status:** Low Priority / Stretch Goal (May Not Implement)
- **Goal:** Play two presets simultaneously (Layered or Keyboard Split) with shared Master FX (`Delay`, `Chorus`, `Phaser`, `Reverb`, `RingMod`) on the summed stereo bus.
- **Constraints & Tradeoffs:**
  - **DSP/CPU Budget:** In `app/bpsynth/audio_engine.c`, the 25-unit DMA budget caps total voices; Layer mode doubles voice cost per key, typically reducing polyphony to ~2–3 notes per layer on heavy patches (Split mode keeps normal shared polyphony).
  - **Engine Refactor:** Move global synth parameters (`synth_params.h`) into `layers[2]` and tag each `PolyVoice_t` with its owning layer.
  - **Storage Options:** Pointer-based (`P:`/`U:` bank+slot references + Master FX, ~32–64 bytes/Perf) vs. self-contained snapshot (two stripped voice-only layers + Master FX, ~320 bytes, fits in 512-byte `SynthPreset` slot or dedicated bank).
  - **UI Effort:** Requires significant UI additions for Layer/Split routing, split point, Layer A/B balance/octave, and Performance save/load.

## Sequencer `PLAY` Toggle vs. `KEY` / `HOLD` / `FREE` Mode & Preset Saving
- **Status:** In Review (`v2.577` has initial `PLAY` ON/OFF toggle + `FREE` deferred start)
- **Current `v2.577` Behavior:**
  - `PLAY` button on `SEQ` toggles `OFF ↔ last active mode` (`KEY`, `HOLD`, or `FREE`) in one press without cycling through `FREE` to stop.
  - `K1: PLAY` on `SEQ -> PLAY` selects `0=OFF, 1=KEY, 2=HOLD, 3=FREE` (`seq_play_mode` / `CC 124`).
  - `KEY` and `HOLD` presets load armed and silent until a key is pressed; `FREE` presets load `OFF` with `FREE` armed for the `PLAY` button.
- **Open Design Question to Decide:**
  - Because `seq_play_mode` is a single `0..3` field (`0=OFF, 1=KEY, 2=HOLD, 3=FREE`) shared with `SynthPreset.seq_playMode`, `CC 124`, SysEx, and the Web GUI, pressing `PLAY` to turn `SEQ` `OFF` before hitting **SAVE** currently saves `0` (`OFF`) instead of `HOLD` or `FREE`.
  - **Option A (Keep current `0..3` model):** Zero Web GUI / SysEx / preset format changes; just leave `HOLD`/`FREE` active (not `OFF`) when saving if you want that mode saved.
  - **Option B (Separate `PLAY` ON/OFF from `MODE` `KEY/HOLD/FREE`):** Lets you stop `HOLD` or `FREE` with `PLAY` and still save the preset in `HOLD` or `FREE` mode, but requires updating the preset format, `CC`/SysEx, and the Web GUI to stay in sync.
