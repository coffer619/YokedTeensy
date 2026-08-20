// YokedTeensy synth — pin wiring reference:
//   Audio I2S out: AudioOutputI2S (pin 7, OUT1A) -> PCM5102
//   Display SPI:   SCK=13 SDI(MOSI)=11 SDO(MISO)=12 CS=10 DC=9 RESET=14 (ILI9488, 480x320)
//   Backlight:     PWM on pin 15 via analogWrite()
//   Mode button:   pin 2 to GND, INPUT_PULLUP — toggles waveform/spectrogram display
//   Waveform btn:  pin 4 to GND, INPUT_PULLUP — cycles sine/triangle/sawtooth/square
//   Octave btn:    pin 34 to GND, INPUT_PULLUP — cycles octave range (below/base/above)
//   Scale btn:     pin 35 to GND, INPUT_PULLUP — toggles C major/C minor
//   Volume pot:    wiper -> pin 24 (A10), outer legs -> 3.3V/GND
//   Filter pot:    wiper -> pin 25 (A11), outer legs -> 3.3V/GND
//   Note buttons:  8x, each to GND, INPUT_PULLUP — scale degrees 1-8, base octave 3:
//                    pin 3  pin 5  pin 16 pin 17
//                    pin 26 pin 28 pin 30 pin 31
#include <Audio.h>
#include <TFT_eSPI.h>

// ---------- Audio graph: 8 fixed-note voices -> filter -> volume -> out ----------
AudioSynthWaveform   voice[8];
AudioEffectEnvelope  env[8];
AudioMixer4          mixA;      // sums voice 0-3
AudioMixer4          mixB;      // sums voice 4-7
AudioMixer4          mixMaster; // sums mixA + mixB
AudioFilterStateVariable filter;
AudioMixer4          volumeMix; // single input, gain used as the volume control
AudioAnalyzeFFT1024  fft;
AudioRecordQueue     scopeQueue;
AudioOutputI2S       audioOut;

AudioConnection c_v0e(voice[0], 0, env[0], 0);
AudioConnection c_v1e(voice[1], 0, env[1], 0);
AudioConnection c_v2e(voice[2], 0, env[2], 0);
AudioConnection c_v3e(voice[3], 0, env[3], 0);
AudioConnection c_v4e(voice[4], 0, env[4], 0);
AudioConnection c_v5e(voice[5], 0, env[5], 0);
AudioConnection c_v6e(voice[6], 0, env[6], 0);
AudioConnection c_v7e(voice[7], 0, env[7], 0);

AudioConnection c_e0(env[0], 0, mixA, 0);
AudioConnection c_e1(env[1], 0, mixA, 1);
AudioConnection c_e2(env[2], 0, mixA, 2);
AudioConnection c_e3(env[3], 0, mixA, 3);
AudioConnection c_e4(env[4], 0, mixB, 0);
AudioConnection c_e5(env[5], 0, mixB, 1);
AudioConnection c_e6(env[6], 0, mixB, 2);
AudioConnection c_e7(env[7], 0, mixB, 3);

AudioConnection c_mA(mixA, 0, mixMaster, 0);
AudioConnection c_mB(mixB, 0, mixMaster, 1);

AudioConnection c_master_filter(mixMaster, 0, filter, 0);
AudioConnection c_filter_volume(filter, 0, volumeMix, 0); // output 0 = lowpass

AudioConnection c_volL(volumeMix, 0, audioOut, 0);
AudioConnection c_volR(volumeMix, 0, audioOut, 1);
AudioConnection c_volFFT(volumeMix, 0, fft, 0);
AudioConnection c_volScope(volumeMix, 0, scopeQueue, 0);

// ---------- Controls ----------
const int BACKLIGHT_PIN = 15;
const int MODE_BUTTON_PIN = 2;
const int WAVEFORM_BUTTON_PIN = 4;
const int OCTAVE_BUTTON_PIN = 34;
const int SCALE_BUTTON_PIN = 35;
const int VOLUME_POT_PIN = A10; // pin 24
const int FILTER_POT_PIN = A11; // pin 25

const int NOTE_PINS[8] = { 3, 5, 16, 17, 26, 28, 30, 31 };
bool noteState[8]             = { false, false, false, false, false, false, false, false };
unsigned long noteLastChange[8] = { 0 };
const unsigned long NOTE_DEBOUNCE_MS = 15;

// Scale degrees as semitones from the root, base octave = C3 (130.813Hz).
const int MAJOR_INTERVALS[8] = { 0, 2, 4, 5, 7, 9, 11, 12 };
const int MINOR_INTERVALS[8] = { 0, 2, 3, 5, 7, 8, 10, 12 };
const float C3_FREQ = 130.813f;
bool isMinor = false;

const int OCTAVE_SHIFTS[3] = { -1, 0, 1 };
const int NUM_OCTAVE_SHIFTS = 3;
int octaveShiftIdx = 1; // starts at shift 0 (C3-C4)

const short WAVE_SHAPES[] = { WAVEFORM_SINE, WAVEFORM_TRIANGLE, WAVEFORM_SAWTOOTH, WAVEFORM_SQUARE };
const char *WAVE_NAMES[]  = { "Sine", "Triangle", "Sawtooth", "Square" };
const int NUM_WAVE_SHAPES = 4;
int waveShapeIdx = 0;

unsigned long lastModeButtonMs = 0;
unsigned long lastWaveButtonMs = 0;
unsigned long lastOctaveButtonMs = 0;
unsigned long lastScaleButtonMs = 0;
const unsigned long BUTTON_DEBOUNCE_MS = 200;

unsigned long lastPotReadMs = 0;
const unsigned long POT_READ_INTERVAL_MS = 20;

// ---------- Display ----------
TFT_eSPI tft = TFT_eSPI();

enum DisplayMode { MODE_WAVEFORM = 0, MODE_SPECTROGRAM = 1 };
DisplayMode displayMode = MODE_WAVEFORM;

int plotX0, plotY0, plotW, plotH;

const int SCOPE_SAMPLES = 640;
int16_t scopeBuf[SCOPE_SAMPLES];

// Spectrum analyzer: frequency on X, magnitude on Y.
const int SPEC_MAX_BIN = 200; // ~8.6kHz at 44.1kHz sample rate / 1024-pt FFT
const int NUM_BARS = 140; // one bar roughly every 1.4 bins for a smoother sweep
int16_t barPrevTop[NUM_BARS];
bool haveBars = false;

int16_t prevTraceY[512];
bool havePrevTrace = false;

unsigned long lastScopeDrawMs = 0;
const unsigned long SCOPE_DRAW_INTERVAL_MS = 50;

void drawStatusLine() {
  tft.fillRect(0, 40, tft.width(), 20, TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  int shift = OCTAVE_SHIFTS[octaveShiftIdx];
  String octLabel = shift == 0 ? "oct 0" : (shift > 0 ? "oct +" + String(shift) : "oct " + String(shift));
  tft.drawString(String(displayMode == MODE_WAVEFORM ? "Waveform" : "Spectrum")
                 + " | " + WAVE_NAMES[waveShapeIdx]
                 + " | " + (isMinor ? "C minor" : "C major")
                 + " | " + octLabel, 10, 40, 2);
}

void clearPlotArea() {
  tft.fillRect(plotX0, plotY0, plotW, plotH, TFT_BLACK);
}

void drawSpectrumAxisLabels() {
  // Sits inside the 12px strip drawSpectrumBars() reserves at the bottom of
  // the plot area (bars stop above it) — drawing below plotH instead runs
  // past the edge of the screen and gets clipped.
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("~90Hz", plotX0 + 2, plotY0 + plotH - 10, 1);
  tft.drawString("~8.6kHz", plotX0 + plotW - 44, plotY0 + plotH - 10, 1);
}

void enterMode(DisplayMode mode) {
  displayMode = mode;
  drawStatusLine();
  clearPlotArea();
  havePrevTrace = false;
  haveBars = false;
  if (mode == MODE_SPECTROGRAM) drawSpectrumAxisLabels();
}

uint16_t heatColor(float mag) {
  if (mag < 0) mag = 0;
  if (mag > 1) mag = 1;
  uint8_t r, g, b;
  float t = mag * 5.0f;
  if (t < 1.0f) { r = 0; g = 0; b = (uint8_t)(t * 255); }
  else if (t < 2.0f) { r = 0; g = (uint8_t)((t - 1.0f) * 255); b = 255; }
  else if (t < 3.0f) { r = 0; g = 255; b = (uint8_t)((3.0f - t) * 255); }
  else if (t < 4.0f) { r = (uint8_t)((t - 3.0f) * 255); g = 255; b = 0; }
  else { r = 255; g = (uint8_t)((5.0f - t) * 255); b = 0; }
  return tft.color565(r, g, b);
}

int findTriggerIndex() {
  int searchEnd = SCOPE_SAMPLES - plotW;
  for (int i = 1; i < searchEnd; i++) {
    if (scopeBuf[i - 1] <= 0 && scopeBuf[i] > 0) return i;
  }
  return 0;
}

void drawWaveform() {
  if (millis() - lastScopeDrawMs < SCOPE_DRAW_INTERVAL_MS) return;
  lastScopeDrawMs = millis();

  int midY = plotY0 + plotH / 2;
  float ampScale = (plotH / 2 - 2) / 32768.0f;
  int trigIdx = findTriggerIndex();

  int prevX = plotX0;
  int prevY = midY - (int)(scopeBuf[trigIdx] * ampScale);
  int erasePrevX = plotX0;
  int erasePrevY = havePrevTrace ? prevTraceY[0] : prevY;
  for (int x = 1; x < plotW; x++) {
    int y = midY - (int)(scopeBuf[trigIdx + x] * ampScale);
    y = constrain(y, plotY0, plotY0 + plotH - 1);

    if (havePrevTrace) {
      tft.drawLine(erasePrevX, erasePrevY, plotX0 + x, prevTraceY[x], TFT_BLACK);
    }
    tft.drawLine(prevX, prevY, plotX0 + x, y, TFT_GREEN);

    erasePrevX = plotX0 + x;
    erasePrevY = prevTraceY[x];
    prevTraceY[x] = y;
    prevX = plotX0 + x;
    prevY = y;
  }
  prevTraceY[0] = midY - (int)(scopeBuf[trigIdx] * ampScale);
  havePrevTrace = true;
}

// Bar spectrum analyzer: frequency increases left-to-right (log-spaced, so
// low/bass content — where this synth's fundamentals live — gets more of the
// width), magnitude is bar height. Only the changed portion of each bar is
// repainted (grown region in color, shrunk region in black) so it doesn't
// flicker at the redraw rate.
// fft.read() returns raw per-bin magnitude, which for this synth's signal
// levels rarely gets past ~0.1 even on a loud note — so bars barely lift off
// the floor and heatColor() never leaves its blue end. Boost it before
// clamping to 0..1 so the full color range and bar height are actually used.
const float SPECTRUM_GAIN = 10.0f;

void drawSpectrumBars() {
  int barWidth = plotW / NUM_BARS;
  int gap = 1;
  int bottom = plotY0 + plotH - 12; // leave room for the axis labels

  for (int i = 0; i < NUM_BARS; i++) {
    int bin = (int)roundf(powf((float)SPEC_MAX_BIN, (float)(i + 1) / NUM_BARS));
    bin = constrain(bin, 1, SPEC_MAX_BIN);
    float mag = fft.read(bin) * SPECTRUM_GAIN;
    if (mag > 1.0f) mag = 1.0f;
    int barH = (int)(mag * (plotH - 12));
    int top = constrain(bottom - barH, plotY0, bottom);

    int x = plotX0 + i * barWidth;
    int w = barWidth - gap;
    if (w < 1) w = 1;

    int prevTop = haveBars ? barPrevTop[i] : bottom;
    if (top < prevTop) {
      tft.fillRect(x, top, w, prevTop - top, heatColor(mag));
    } else if (top > prevTop) {
      tft.fillRect(x, prevTop, w, top - prevTop, TFT_BLACK);
    }
    barPrevTop[i] = top;
  }
  haveBars = true;
}

// ---------- Control handling ----------
void updateVoiceFrequencies() {
  const int *intervals = isMinor ? MINOR_INTERVALS : MAJOR_INTERVALS;
  int shift = OCTAVE_SHIFTS[octaveShiftIdx];
  for (int i = 0; i < 8; i++) {
    float freq = C3_FREQ * powf(2.0f, (intervals[i] + shift * 12) / 12.0f);
    voice[i].frequency(freq);
  }
}

void checkModeButton() {
  if (digitalRead(MODE_BUTTON_PIN) == LOW && millis() - lastModeButtonMs > BUTTON_DEBOUNCE_MS) {
    lastModeButtonMs = millis();
    enterMode(displayMode == MODE_WAVEFORM ? MODE_SPECTROGRAM : MODE_WAVEFORM);
  }
}

void checkWaveformButton() {
  if (digitalRead(WAVEFORM_BUTTON_PIN) == LOW && millis() - lastWaveButtonMs > BUTTON_DEBOUNCE_MS) {
    lastWaveButtonMs = millis();
    waveShapeIdx = (waveShapeIdx + 1) % NUM_WAVE_SHAPES;
    for (int i = 0; i < 8; i++) {
      voice[i].begin(WAVE_SHAPES[waveShapeIdx]);
    }
    drawStatusLine();
  }
}

void checkOctaveButton() {
  if (digitalRead(OCTAVE_BUTTON_PIN) == LOW && millis() - lastOctaveButtonMs > BUTTON_DEBOUNCE_MS) {
    lastOctaveButtonMs = millis();
    octaveShiftIdx = (octaveShiftIdx + 1) % NUM_OCTAVE_SHIFTS;
    updateVoiceFrequencies();
    drawStatusLine();
  }
}

void checkScaleButton() {
  if (digitalRead(SCALE_BUTTON_PIN) == LOW && millis() - lastScaleButtonMs > BUTTON_DEBOUNCE_MS) {
    lastScaleButtonMs = millis();
    isMinor = !isMinor;
    updateVoiceFrequencies();
    drawStatusLine();
  }
}

void checkNoteButtons() {
  for (int i = 0; i < 8; i++) {
    bool pressed = (digitalRead(NOTE_PINS[i]) == LOW);
    if (pressed != noteState[i] && millis() - noteLastChange[i] > NOTE_DEBOUNCE_MS) {
      noteLastChange[i] = millis();
      noteState[i] = pressed;
      if (pressed) {
        env[i].noteOn();
      } else {
        env[i].noteOff();
      }
    }
  }
}

void updatePots() {
  if (millis() - lastPotReadMs < POT_READ_INTERVAL_MS) return;
  lastPotReadMs = millis();

  float volNorm = analogRead(VOLUME_POT_PIN) / 1023.0f;
  volumeMix.gain(0, volNorm * 0.7f); // headroom so multi-note chords don't clip

  float filtNorm = analogRead(FILTER_POT_PIN) / 1023.0f;
  float cutoff = 80.0f * powf(100.0f, filtNorm); // ~80Hz .. 8kHz, exponential feel
  filter.frequency(cutoff);
}

void setup() {
  AudioMemory(60);

  pinMode(BACKLIGHT_PIN, OUTPUT);
  analogWrite(BACKLIGHT_PIN, 255);
  pinMode(MODE_BUTTON_PIN, INPUT_PULLUP);
  pinMode(WAVEFORM_BUTTON_PIN, INPUT_PULLUP);
  pinMode(OCTAVE_BUTTON_PIN, INPUT_PULLUP);
  pinMode(SCALE_BUTTON_PIN, INPUT_PULLUP);
  for (int i = 0; i < 8; i++) {
    pinMode(NOTE_PINS[i], INPUT_PULLUP);
  }

  for (int i = 0; i < 8; i++) {
    voice[i].begin(WAVE_SHAPES[waveShapeIdx]);
    voice[i].amplitude(0.4f);
    env[i].attack(5);
    env[i].decay(50);
    env[i].sustain(0.7f);
    env[i].release(200);
  }
  updateVoiceFrequencies();

  filter.resonance(0.7f);
  filter.frequency(4000);
  volumeMix.gain(0, 0.35f);

  fft.windowFunction(AudioWindowHanning1024);
  scopeQueue.begin();

  tft.init();
  tft.setRotation(3); // landscape, rotated 180 from the original orientation
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("YokedTeensy", 10, 10, 4);

  plotX0 = 0;
  plotY0 = 65;
  plotW = tft.width();
  plotH = tft.height() - plotY0 - 5;
  if (plotH > 512) plotH = 512;

  enterMode(MODE_WAVEFORM);
}

void loop() {
  checkModeButton();
  checkWaveformButton();
  checkOctaveButton();
  checkScaleButton();
  checkNoteButtons();
  updatePots();

  while (scopeQueue.available()) {
    int16_t *block = scopeQueue.readBuffer();
    memmove(scopeBuf, scopeBuf + 128, (SCOPE_SAMPLES - 128) * sizeof(int16_t));
    memcpy(scopeBuf + (SCOPE_SAMPLES - 128), block, 128 * sizeof(int16_t));
    scopeQueue.freeBuffer();
  }

  if (displayMode == MODE_WAVEFORM) {
    drawWaveform();
  } else if (fft.available()) {
    drawSpectrumBars();
  }
}
