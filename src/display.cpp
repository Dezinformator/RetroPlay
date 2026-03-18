#include "display.h"
#include "config.h"

TFT_eSPI   tft;
TFT_eSprite fb(&tft);

static int currentBrightness = 255;

void display_init() {
    Serial.println("[DISPLAY] Инициализация...");
    pinMode(PIN_BL, OUTPUT);
    display_brightness(SETTINGS_BL_DEFAULT);

    tft.init();
    tft.setRotation(0);          // портретная ориентация 170×320
    tft.fillScreen(COL_BLACK);

    fb.createSprite(SCR_W, SCR_H);
    fb.setSwapBytes(true);
    fb.fillSprite(COL_BLACK);

    Serial.printf("[DISPLAY] OK. Фреймбуфер: %dx%d\n", SCR_W, SCR_H);
}

void display_flush() {
    fb.pushSprite(0, 0);
}

void display_brightness(uint8_t val) {
    currentBrightness = val;
    analogWrite(PIN_BL, val);
}

int display_get_brightness() {
    return currentBrightness;
}