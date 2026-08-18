// YokedTeensy synth — pin wiring reference:
//   Audio I2S:   AudioInputI2S (pin 8, IN1) <- PCM1808, AudioOutputI2S (pin 7, OUT1A) -> PCM5102
//                PCM1808/PCM5102 are hardware-strapped (FMT/MD0/MD1/SCK grounded), not I2C-controlled.
//   Display SPI: SCK=13 SDI(MOSI)=11 SDO(MISO)=12 CS=10 DC=9 RESET=14 (ILI9488, 480x320)
//   Backlight:   PWM on pin 15 via analogWrite()
#include <Audio.h>
#include <TFT_eSPI.h>

AudioInputI2S  audioIn;
AudioOutputI2S audioOut;
AudioConnection patchCord1(audioIn, 0, audioOut, 0);
AudioConnection patchCord2(audioIn, 1, audioOut, 1);

TFT_eSPI tft = TFT_eSPI();

const int BACKLIGHT_PIN = 15;

void setup() {
  AudioMemory(12);

  pinMode(BACKLIGHT_PIN, OUTPUT);
  analogWrite(BACKLIGHT_PIN, 255);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("YokedTeensy", 10, 10, 4);
}

void loop() {
}
