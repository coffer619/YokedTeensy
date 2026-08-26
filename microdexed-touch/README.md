# MicroDexed-touch build

A separate, parallel project from the custom synth in [`../src`](../src) —
this one is the actual [MicroDexed-touch](https://codeberg.org/positionhigh/MicroDexed-touch)
firmware (DX7-compatible FM synth / groovebox), vendored as a git submodule
and built for this hardware:

- Teensy 4.1
- PCM5102 I2S DAC
- Hosyond 3.2" ILI9341 320x240 SPI touch display (XPT2046 touch controller)
- 2x rotary encoders with push button (KY-040 breakout modules)

**Use `positionhigh/MicroDexed-touch`, not `dcoredump/MicroDexed-touch`.**
The dcoredump repo is a stale mirror — its last commit is March 2023 and
its newest tag is `v1.3.2`. This project initially tracked it by mistake
and sat on 1.4.9b4 for a while, missing three years of features (whole
menus, e.g. instrument filter, simply don't exist in that version).
positionhigh is the active maintainer; `config.h`'s own copyright header
(`M. Koslowski <positionhigh@gmx.de>`) and the upstream readme both point
there. Currently tracking **1.9.960**.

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
| ENC_L_PIN_A / ENC_L_PIN_B | 28 / 29 | Left encoder (menu/back) — swapped vs upstream, see below |
| BUT_L_PIN | 25 | Left encoder push |
| ENC_R_PIN_A / ENC_R_PIN_B | 32 / 31 | Right encoder (select/value) — swapped vs upstream |
| BUT_R_PIN | 30 | Right encoder push |
| Encoder `+` (VCC) | **3.3V** | **Must be connected.** KY-040 modules carry onboard pull-ups on CLK/DT that tie to this pin — see below |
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

### SD data silently beats compiled defaults

Settings that look like they live in `config.h` are frequently overridden
by JSON on the SD card, with no warning. This has already cost time twice:

- **`sys.json`** stores `display_rotation` and `touch_rotation`. The
  firmware auto-saves system settings, so once the UI has been used at all
  the card pins these values and `TOUCH_ROTATION_DEFAULT` becomes inert.
  Two reflashes changed nothing before this was spotted.
- **`msp_presets.json`** stores each multisample player's `midi_channel`,
  loaded with ArduinoJson's fallback operator
  (`data_json[i]["midi_channel"] | DEFAULT_MSP_MIDI_CHANNEL_INST0`), so the
  compiled default only applies when the key is *absent* — and it never is.

**If a `config.h` change appears to have no effect, suspect the card
first.** Either edit the JSON on the card, delete the file to fall back to
the compiled default, or set the value through the UI (which rewrites the
JSON properly). Note the debug boot log prints the values actually in use
— `TOUCHCAL rot=2` is what finally gave this away.

### The SPI1-vs-SPI0 trap (read this before changing display pins)

Upstream's reference hardware runs **display and touch together on
`SPI1`** — that's why stock `config.h` uses pins 26/27/39, which are
`SPI1`'s MOSI/SCK/MISO on a Teensy 4.1. This build instead puts them on
`SPI`/**SPI0** (11/12/13) to fit the low-pin layout.

That single change broke things in **three separate places**, each
failing silently with no error message. All three are patched in the
submodule, but they're worth knowing about, because anything that moves
these pins again — or a future upstream merge — can reintroduce them:

1. **`touch.begin()` defaults to `SPI1`.** Its signature is
   `begin(SPIClass &wspi = SPI1)`. Called bare, touch talks to SPI1's
   pins where nothing is wired, and reads a constant `x=0 y=0 z=4095`.
   Fixed by passing `SPI` explicitly. This one initially looked like a
   dead touch controller — it wasn't.
2. **`ILI9341_t3n::begin()` hardcoded `_pspi = &SPI1`**, ignoring the
   pins handed to its own constructor, then called `SPI1.setMOSI(11)`
   (invalid for SPI1). Completely blank panel, no error. Patched to pick
   whichever bus actually owns the configured pins.
3. **Display rotation was never applied at boot.**
   `_setup_rotation_and_encoders()` sets touch rotation but not display
   rotation for `GENERIC_DISPLAY`, so `DISPLAY_ROTATION_DEFAULT` was
   ignored and the UI came up 90° out.

The general lesson: on a Teensy 4.1, `SPI` (LPSPI4) and `SPI1` (LPSPI3)
are entirely separate peripherals on different pins. A library that
silently defaults to one of them will appear to work — it initialises
fine, returns no error — while driving pins nothing is connected to.
When a display or touch device is inexplicably dead, **check which bus
the driver actually chose**, not just the pin numbers in `config.h`.

**Connect the encoders' `+` pin to 3.3V — not 5V, and not left floating.**
KY-040 modules have onboard ~10k pull-up resistors on CLK and DT that tie
to `+`. Leaving it unconnected doesn't just remove the pull-ups: it ties
CLK, DT and SW together through a floating node, so transitions on one
line bleed into the others and a rotation intermittently registers as a
*button press*. Connecting `+` to 3.3V fixed it outright. It must be 3.3V
— the Teensy 4.1's GPIOs are not 5V tolerant, and those pull-ups would put
the full rail onto CLK/DT.

The L/R pin triples are also swapped relative to upstream, because the
encoders are physically mounted the other way round on this board. Each
triple moves as a unit, so A/B order — and therefore rotation direction —
is unchanged. Direction is a separate setting (*reverse encoder pins* in
System settings), which swaps A and B rather than L and R.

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
pio run -e progmem-resistive_touch            # build
pio run -e progmem-resistive_touch -t upload  # build + flash
```

`progmem-resistive_touch` is the env that matches this hardware: no PSRAM
and no external SPI flash chip (`COMPILE_FOR_PROGMEM`), and resistive
XPT2046 touch rather than a capacitive panel. Upstream defines a lot of
other envs for PSRAM boards, capacitive displays, RA8875 panels and so on
— none of those apply here.

Upstream pins `platform = teensy@5.0` itself, and the build is clean on it
out of the box. Uploads go through `teensy-gui` (PlatformIO's default for
this platform), which hands the hex to the separate Teensy Loader app. If
the board isn't already in bootloader mode, press its pushbutton. Note
that `pio run -t upload` reports success once it has *launched* the loader
— a suspiciously fast "success" can mean the GUI opened but never wrote
anything, so confirm the board re-enumerates afterward.

Note when cloning: upstream commits built `.hex` binaries into history, so
a full clone pulls ~1.5GB. `git clone --depth 1` gets the working tree in
well under a minute instead.

See [`doc/complete_wiring.png`](MicroDexed-touch/doc/complete_wiring.png)
and [`doc/display-wire.png`](MicroDexed-touch/doc/display-wire.png) in the
submodule for the upstream reference wiring diagrams, and the project wiki
(linked from its [readme](MicroDexed-touch/readme.md)) for the full build
guide.

## Status / TODO

- [x] Migrated off the stale `dcoredump` mirror (1.4.9b4, March 2023) to
      the maintained `positionhigh` repo at **1.9.960**. Two workarounds
      the old version needed are now obsolete: pinning `teensy@4.17`
      (upstream pins `teensy@5.0` itself) and patching a stray
      `using namespace std;` out of `TeensyVariablePlayback` (it made
      Arduino's `byte` ambiguous against `std::byte`). The 1.4.9-era local
      changes are archived at
      [`migration-notes/1.4.9-customizations.patch`](migration-notes/1.4.9-customizations.patch).
- [x] Builds and flashes cleanly with `pio run -e progmem-resistive_touch`.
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
- [x] Display re-verified on 1.9.960 — renders in the correct orientation
      after the SPI-bus and boot-rotation fixes (see the SPI1 trap above).
- [x] Touch re-verified at the driver level on 1.9.960 — pressing reports
      real coordinates and `z` up to ~2200 against a 400 threshold. Not yet
      confirmed end-to-end in the UI, since the current screen is an SD
      error dialog whose "go main" control is probably encoder-bound.
- [x] SD card refreshed with 1.9.960-era content from the new
      `MicroDexed-touch/addon/SD/` — the invalid-data error screen is gone.
      Card contents are version-specific: 1.4.9's data is rejected by
      1.9.960, so re-copy this whenever the firmware is upgraded.
- [ ] Assign MIDI channels. Encoder-free options if needed before the
      encoders arrive: change the `DEFAULT_*_MIDI_CHANNEL` values in
      `config.h` and reflash, or edit the `midi_channel` keys directly in
      the SD card's JSON. Note SD values *override* the compiled defaults
      when present, so editing the card is the more reliable of the two.
- [ ] Consider whether a PSRAM or external-flash build is worth the extra
      hardware; upstream now has envs for both (`psram-*`, and the sample
      library grows well past what PROGMEM holds).
- [x] Encoders (KY-040 modules) wired and working. Two gotchas, both
      covered above: `+` must go to 3.3V or rotations register as button
      presses, and the L/R triples are swapped to match how they're
      physically mounted.
- [x] Touch calibrated — rotation 1, determined by pressing all four
      corners and working back through the driver's transform.
- [ ] Remove the temporary touch-rotation override in
      `_setup_rotation_and_encoders()` once the card's `sys.json` holds 1.
      Setting *Touch rotation* from the System settings menu rewrites it
      correctly, after which the forced line can go.
- [ ] Turn `DEBUG` back off in `config.h` now that bring-up is done, if the
      serial logging is no longer wanted.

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
