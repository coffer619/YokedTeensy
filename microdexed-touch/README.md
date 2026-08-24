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
| CS (`TFT_CS`) | 2 | |
| Reset (`TFT_RST`) | 3 | |
| DC/RS (`TFT_DC`) | 4 | |
| SDI / `TFT_MOSI` | 11 | fixed hardware SPI0 pin — bit-banging it would make the touch UI laggy. **Direction matters**: Teensy → display; swapping with SDO is a classic "powered, backlit, nothing renders" mistake |
| SCK / `TFT_SCK` | 13 | fixed hardware SPI0 clock pin |
| LED | 3.3V | backlight, wired straight to the power rail — this firmware doesn't drive a backlight pin in software, so it must never land on a GPIO |
| SDO / `TFT_MISO` | 12 | fixed hardware SPI0 pin. Direction: display → Teensy |
| T_CLK | 13 | same wire as SCK — touch shares the display's SPI bus, not a separate pin |
| T_CS (`TFT_TOUCH_CS`) | 5 | |
| T_DIN | 11 | same wire as SDI/MOSI |
| T_DO | 12 | same wire as SDO/MISO |
| T_IRQ (`TFT_TOUCH_IRQ`) | 8 | |
| DAC DIN | 7 | fixed hardware I2S data-out pin — the one exception to 18–23 |
| DAC LRCK | 20 | |
| DAC BCK | 21 | |
| PCM5102_MUTE_PIN (XSMT) | 22 | |
| DAC SCK/MCLK | 23 | not connected — module's SCK strapped to GND (internal PLL) |
| DAC VIN | **own rail** | must NOT share the display's 3.3V rail — see the audio note below |
| ENC_L_PIN_A / ENC_L_PIN_B | 32 / 31 | Left encoder (menu/back) |
| BUT_L_PIN | 30 | Left encoder push |
| ENC_R_PIN_A / ENC_R_PIN_B | 28 / 29 | Right encoder (select/value) |
| BUT_R_PIN | 25 | Right encoder push |
| SDCARD_TEENSY_* | built-in SD | Teensy 4.1 onboard microSD |
| SDCARD_AUDIO_* | unused | only applies to the legacy PJRC Audio Shield SD slot; not used with `I2S_AUDIO_ONLY` |

CS/Reset/DC/T_CS/T_IRQ landed on `2`/`3`/`4`/`5`/`8` rather than the more
obvious `0`/`1`/`2`/`4`/`5` because `config.h` sets `MIDI_DEVICE_DIN` to
`Serial1`, whose hardware UART always claims pins `0`/`1` at boot — that
silently fought the display's CS/RST lines and was the actual cause of an
early "backlit but blank" screen (see git history in the submodule for the
full debugging trail). Pin `6` is also skipped, reserved for
`FlashChipSelect` if the project ever moves to the `flashmem` build.

Spare pins left free: `6`, `9`, `10` (display block) and `18`, `19` (DAC
block).

One non-obvious dependency: the *original* reference `config.h` had the
display itself on pins 26/27/39 — that's the Teensy 4.1's `SPI1`
peripheral's default pinout, not `SPI`/SPI0's 11/12/13. Display and touch
were originally paired on `SPI1` together. Moving the display to SPI0
(for this 0–12 layout) required also telling `touch.begin()` to use
`SPI` explicitly (it defaults to `SPI1` otherwise) — see the submodule's
`touch.begin(SPI)` fix. If either the display or touch pins ever move to
a different SPI bus again, both need to agree on which one.

**Give the PCM5102 its own power rail.** Sharing the display's 3.3V rail
produced clicky, gritty audio, with clicks landing exactly when the
touchscreen was pressed. The tell that this was electrical rather than a
software problem: the firmware's own stats showed `XRUN : 0` over a
45-second capture with CPU steady at ~30% — the audio engine never
missed a buffer. The display's SPI writes and backlight draw current in
bursts (a redraw on touch is a big one), and that ripple coupled into
the DAC's analog section through the shared supply. Separating the rails
cleared it up. Rule of thumb: grit or clicks while `XRUN` stays 0 means
look at power, not code.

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

`platformio.ini` pins `platform = teensy@4.17` (Teensyduino 1.57, GCC
5.4.1) rather than the latest `teensy` platform. Newer platform releases
(4.18+) bundle a newer USBHost_t36 and libstdc++ that this codebase's
vendored `third-party/TeensyTimerTool/src/frequency.h` and
`midi_devices.hpp` don't compile against — see
[Codeberg issue #149](https://codeberg.org/positionhigh/MicroDexed-touch/issues/149).
Don't bump the platform version without re-checking that issue.

Upload protocol is pinned to `teensy-gui` (opens the separate Teensy
Loader app) rather than `teensy-cli` — the CLI uploader bundled with this
older platform (`teensy_loader_cli` v2.2) can't parse this firmware's
hex file (~4.2MB of embedded PROGMEM sample data errors out around line
65553). If the board isn't already in bootloader mode, press its
pushbutton; the GUI reports success once the flash actually completes
(a same-second "success" from `pio run -t upload` without that window
doing real work means it only launched the GUI, not that it flashed).

See [`doc/complete_wiring.png`](MicroDexed-touch/doc/complete_wiring.png)
and [`doc/display-wire.png`](MicroDexed-touch/doc/display-wire.png) in the
submodule for the upstream reference wiring diagrams, and the project wiki
(linked from its [readme](MicroDexed-touch/readme.md)) for the full build
guide.

## Status / TODO

- [x] Builds and flashes successfully with `platform = teensy@4.17` +
      `upload_protocol = teensy-gui`.
- [x] Display confirmed working on real hardware (VCC on 3.3V, SDI/SDO
      un-swapped, CS/RST/DC clear of the Serial1-claimed pins 0/1).
- [x] Touch confirmed working. Root cause of the earlier "dead touch"
      readings: `XPT2046_Touchscreen::begin()` defaults to `SPI1` (a
      separate hardware peripheral on different pins — MISO=1, MOSI=26,
      SCK=27 on the Teensy 4.1), not `SPI`/SPI0, which is what the
      display and our wiring actually use. The sketch called
      `touch.begin()` with no argument, so touch was talking to nothing.
      Fixed in the submodule (`touch.begin(SPI);`) — no rewiring needed.
      (An earlier version of this note wrongly concluded the touch
      hardware itself was defective; it wasn't — that was a bug in
      diagnosis, not the board.)
- [x] Audio clicking / poor quality fixed by moving the PCM5102 onto its
      own power rail, off the display's 3.3V — see the power note above.
- [x] microSD card loaded and working — the `ERROR` bank/voice names are
      gone. Card is FAT32 with the contents of
      `MicroDexed-touch/addon/SD/` (100 `.syx` banks, DRUMS, PERFORMANCE
      — ~14MB) copied to the **card root**, i.e. `/DEXED`, `/DRUMS`,
      `/PERFORMANCE` at top level, not nested inside an `SD/` folder.
      Note: this PC has no card reader, so the card has to be written
      elsewhere (or via a temporary MTP firmware — see below).
- [ ] Decide on `progmem` vs `flashmem` build (whether an external SPI flash
      chip gets added for the full sample library).
- [ ] Wire up the two encoders per the pin table above and verify menu
      navigation. **This is the remaining blocker for actually using the
      synth** — menu scrolling and nearly all parameter editing (volume
      included) are encoder-only; touch covers just the virtual keyboard
      and a few dedicated screens. Going with KY-040 breakout modules,
      since bare EC11 pins bend on breadboard insertion (see the encoder
      note above).
- [ ] Once the encoders are in, turn `DEBUG` back off in `config.h` if the
      serial logging is no longer needed.

### Loading the SD card without a card reader

This PC has no SD card reader, and MicroDexed-touch does not expose the
card over USB — Teensyduino has no USB mass-storage device mode, so a card
sitting in the Teensy is invisible to the host. If the card ever needs
rewriting and no reader is available, there is a prebuilt workaround: a
throwaway MTP firmware that presents the built-in SD slot to the PC as a
portable device in Explorer. Flash it, copy files, then flash
MicroDexed-touch back over it.

It needs [MTP_Teensy](https://github.com/KurtE/MTP_Teensy) plus one local
patch: `src/MTP_USBFS_Callbacks.cpp` must be stubbed out, since it targets
USB *host* filesystems and needs a newer `USBHost_t36` than Teensyduino
1.57 ships. Nothing else in the library references its symbols, so blanking
the file is safe.
