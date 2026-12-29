# EPIC Synth

Custom Virtual Analog & FM synthesizer firmware, browser simulator/updater, and Web GUI editor for the **M-VAVE FM-1** hardware, created by **Blaine Perkins**.

## Live Web Tools & Downloads

- **EPIC Synth Portal:** https://synthetech.github.io/EPIC-Synth/
- **Web Simulator & FM-1 Firmware Updater (`v2.578`):** https://synthetech.github.io/EPIC-Synth/sim.html
- **Hosted Web GUI Editor (WebMIDI):** https://synthetech.github.io/EPIC-Synth/editor/
- **Offline Web GUI Editor (`.zip`):** https://synthetech.github.io/EPIC-Synth/downloads/EPIC-Synth-Web-Editor.zip
- **Latest Firmware Release (`v2.578` / `FM-1_8000206`):** https://github.com/Synthetech/EPIC-Synth/releases/tag/v2.578

## Highlights

- **Dual Synth Engines:** `SUPER` (Virtual Analog / SuperSaw / PWM / Sub) and `CLASSIC` (Dual Osc + Sub) with Dual Filters, Pre-Drive, Amp/Filter/Pitch Envelopes, dual LFOs, and Stereo FX (`Delay`, `Chorus`, `Phaser`, `Reverb`, `RingMod`).
- **Performance Tools:** Multi-mode Arpeggiator, 32-step Sequencer (`KEY`, `HOLD`, `FREE` modes, beat-loop chop, scale quantize), and Rhythmic Gater.
- **Overhauled Hardware OLED UI:** High-legibility VA-themed layouts, preset browser, preset manager, and global settings (`MIDI RX`, `CLK SYNC`, `POLY GLIDE`, `BT`, `ABOUT`).
- **WebMIDI Integration:** Flash firmware directly from the browser simulator page or edit patches live with the Web GUI editor.

## Updating FM-1 Hardware

1. Open the [Web Sim & FM-1 Updater](https://synthetech.github.io/EPIC-Synth/sim.html) in **Chrome** or **Edge** (WebMIDI required).
2. Make sure the Web GUI Editor and any other MIDI apps are closed before flashing so USB-MIDI isn't held exclusively by another tab/app.
3. Keep the FM-1 powered during the update. If a previous update ever stalled, flash stock `sdk/firmware/FM-1_015.fwsc` first to reset the bootloader state, then flash `v2.578`.

## Building from Source

Requires Windows x64, PowerShell, `curl.exe`, and `tar.exe`. Firmware builds also require the JieLi PI32v2 clang 4.0.1 r3 toolchain (`bin/clang.exe`).

```powershell
.\build.bat --web
$env:FM1_PI32_TOOLCHAIN = 'C:\JL\pi32'
.\build.bat --package
```

- First web build downloads WASI SDK 27 (set `FM1_WASI_SDK` to reuse an existing installation).
- Outputs:
  - `build/preview/index.html` (simulator preview)
  - `build/official-web/FM1-Official-Open-Source.html` (self-contained simulator + FM-1 WebMIDI updater)
  - `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc` (firmware package)

## License & Attribution

- Application code: [GPLv3 with an SDK linking exception](LICENSE.md); files with other license notices retain their terms.
- Built on the M-VAVE FM1 Open SDK (`sdk/lib/libfm1_engine.a` is supplied as a binary). See [THIRD_PARTY.md](THIRD_PARTY.md) for SDK terms and third-party notices.
