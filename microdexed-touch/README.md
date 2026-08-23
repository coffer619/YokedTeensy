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
only pin numbers needed remapping. [`config.h`](MicroDexed-touch/MicroDexed-touch/config.h)
has been re-pinned so the **display + touch pins follow the order printed
on the Hosyond module's silkscreen** (VCC, GND, CS, Reset, DC/RS, SDI, SCK,
LED, SDO, then T_CLK, T_CS, T_DIN, T_DO, T_IRQ), packed onto the lowest
free pins in 0–12, and the **DAC sits on pins 18–23** — except for the
handful of pins the Teensy 4.1's silicon fixes in place and can't be
moved. See [`docs/wiring.html`](docs/wiring.html) for the full diagram and
the reasoning behind each exception.

| Pin name | Teensy pin | Notes |
|---|---|---|
| VCC | 3.3V | display + touch power rail |
| GND | GND | display + touch ground rail |
| CS (`TFT_CS`) | 0 | |
| Reset (`TFT_RST`) | 1 | |
| DC/RS (`TFT_DC`) | 2 | |
| SDI / `TFT_MOSI` | 11 | fixed hardware SPI0 pin — bit-banging it would make the touch UI laggy |
| SCK / `TFT_SCK` | 13 | fixed hardware SPI0 clock pin |
| LED | 3 | backlight; not driven by this firmware — wire to 3.3V instead, or add `pinMode`/`digitalWrite` code |
| SDO / `TFT_MISO` | 12 | fixed hardware SPI0 pin |
| T_CLK | 13 | same wire as SCK — touch shares the display's SPI bus, not a separate pin |
| T_CS (`TFT_TOUCH_CS`) | 4 | |
| T_DIN | 11 | same wire as SDI/MOSI |
| T_DO | 12 | same wire as SDO/MISO |
| T_IRQ (`TFT_TOUCH_IRQ`) | 5 | |
| DAC DIN | 7 | fixed hardware I2S data-out pin — the one exception to 18–23 |
| DAC LRCK | 20 | |
| DAC BCK | 21 | |
| PCM5102_MUTE_PIN (XSMT) | 22 | |
| DAC SCK/MCLK | 23 | not connected — module's SCK strapped to GND (internal PLL) |
| ENC_L_PIN_A / ENC_L_PIN_B | 32 / 31 | Left encoder (menu/back) |
| BUT_L_PIN | 30 | Left encoder push |
| ENC_R_PIN_A / ENC_R_PIN_B | 28 / 29 | Right encoder (select/value) |
| BUT_R_PIN | 25 | Right encoder push |
| SDCARD_TEENSY_* | built-in SD | Teensy 4.1 onboard microSD |
| SDCARD_AUDIO_* | unused | only applies to the legacy PJRC Audio Shield SD slot; not used with `I2S_AUDIO_ONLY` |

Spare pins left free: `6`, `8`, `9`, `10` (display block) and `18`, `19`
(DAC block).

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
