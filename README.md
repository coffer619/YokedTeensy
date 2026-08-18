# YokedTeensy

Firmware project for a Teensy 4.1-based synthesizer with an ILI9488 SPI
display, using the PCM1808 (ADC in) and PCM5102 (DAC out) I2S audio codecs.

## Dependencies

This repo tracks its external dependencies as git submodules under `lib/`.
After cloning, fetch them with:

```sh
git submodule update --init --recursive
```

| Path | Repo | Purpose |
|---|---|---|
| `lib/teensy-cores` | [PaulStoffregen/cores](https://github.com/PaulStoffregen/cores) | Teensyduino core, pinned reference copy. The `Audio` library it ships (`AudioInputI2S`, `AudioOutputI2S`) is what drives the PCM1808/PCM5102 — both chips are hardware-strapped (FMT/MD0/MD1/SCK grounded), not I2C-controlled, so no separate codec library is needed. |
| `lib/TFT_eSPI` | [Bodmer/TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) | Primary display driver for the ILI9488 in 4-wire SPI mode. Teensy 4.x is treated as a "generic processor" (standard Arduino SPI calls) — plenty fast at ~480x320 with a 600MHz Teensy 4.1. |
| `lib/ILI9488-alt` | [jaretburkett/ILI9488](https://github.com/jaretburkett/ILI9488) | Lightweight Adafruit-GFX-style alternative to TFT_eSPI, kept in reserve if a simpler API is ever preferred over TFT_eSPI's config surface. Not wired into the build by default. |

**Skipped:** `ILI948x_t41_p`, `ILI9488p`, `ILI948x_t4_mm` — these are 8-bit
parallel-bus ILI9488 drivers and don't apply; this project wires the display
over 4-wire SPI (SCK/SDI/SDO/CS/DC/RESET).

## Build

This is a [PlatformIO](https://platformio.org/) project targeting `teensy41`.
The Teensyduino core + Audio Library come from PlatformIO's own `teensy`
platform (`framework = arduino`) — `lib/teensy-cores` is a vendored
reference copy only, not part of the build path.

```sh
pio run
pio run -t upload
```

### Display pin config

TFT_eSPI is configured entirely through `build_flags` in `platformio.ini`
(`USER_SETUP_LOADED=1`), so the vendored submodule doesn't need local edits:

```
TFT_MISO=12  TFT_MOSI=11  TFT_SCLK=13  TFT_CS=10  TFT_DC=9  TFT_RST=14
SPI_FREQUENCY=27000000
```

This matches the project pinout: pins 13/11/12/10/9/14, and the display is
the only device on that SPI bus (its SDO does not tristate when CS is high,
so it can't safely share a bus with other SPI devices).

### Backlight

No library needed — just `analogWrite(15, brightness)` (PWM), as done in
`src/main.cpp`.

### Wiring summary

- `AudioInputI2S` (pin 8, IN1) <- PCM1808
- `AudioOutputI2S` (pin 7, OUT1A) -> PCM5102
- ILI9488 SPI: SCK=13, SDI(MOSI)=11, SDO(MISO)=12, CS=10, DC=9, RESET=14
- Backlight PWM: pin 15
