# MicroDexed-touch build

A separate, parallel project from the custom synth in [`../src`](../src) —
this one is the actual [MicroDexed-touch](https://codeberg.org/dcoredump/MicroDexed-touch)
firmware (DX7-compatible FM synth / groovebox), vendored as a git submodule
and built for this hardware:

- Teensy 4.1
- PCM5102 I2S DAC
- Hosyond 3.2" ILI9341 320x240 SPI touch display (XPT2046 touch controller)
- 2x EC11 rotary encoders with push button

This matches MicroDexed-touch's own reference hardware almost exactly, so
the stock [`config.h`](MicroDexed-touch/MicroDexed-touch/config.h) pinout
should work with little or no change:

| Signal | Pin | Notes |
|---|---|---|
| TFT_DC | 37 | |
| TFT_CS | 41 | |
| TFT_RST | 24 | |
| TFT_SCK | 27 | |
| TFT_MISO | 39 | |
| TFT_MOSI | 26 | |
| TFT_TOUCH_IRQ | 33 | XPT2046 |
| TFT_TOUCH_CS | 38 | XPT2046 |
| ENC_L_PIN_A / ENC_L_PIN_B | 32 / 31 | Left encoder (menu/back) |
| BUT_L_PIN | 30 | Left encoder push |
| ENC_R_PIN_A / ENC_R_PIN_B | 28 / 29 | Right encoder (select/value) |
| BUT_R_PIN | 25 | Right encoder push |
| PCM5102_MUTE_PIN | 34 | XSMT soft-mute |
| SDCARD_TEENSY_* | built-in SD / 11 / 13 | Teensy 4.1 onboard microSD |
| SDCARD_AUDIO_* | 10 / 7 / 14 | optional external serial flash for samples |

`I2S_AUDIO_ONLY` is already defined for the PCM5102 path (no I2C codec
control needed — same as the main synth project).

## Building

```sh
cd microdexed-touch/MicroDexed-touch
git submodule update --init --recursive   # pulls its own nested deps (third-party/, msfa, etc.)
pio run -e progmem          # no external SPI flash chip wired up
# or: pio run -e flashmem   # if/when an external serial flash chip is added, per doc/complete_wiring.png
pio run -e progmem -t upload
```

See [`doc/complete_wiring.png`](MicroDexed-touch/doc/complete_wiring.png)
and [`doc/display-wire.png`](MicroDexed-touch/doc/display-wire.png) in the
submodule for the upstream reference wiring diagrams, and the project wiki
(linked from its [readme](MicroDexed-touch/readme.md)) for the full build
guide.

## Status / TODO

- [ ] Confirm which touch-display header pinout the Hosyond board actually
      exposes and cross-check against the `TFT_*` / `TFT_TOUCH_*` defines
      above — Hosyond's silkscreen labeling may not match 1:1.
- [ ] Decide on `progmem` vs `flashmem` build (whether an external SPI flash
      chip gets added for the full sample library).
- [ ] Wire up the two EC11 encoders per the pin table above and verify menu
      navigation before touching any synth-engine code.
