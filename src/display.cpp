#include "display.h"
#include "config.h"

TFT_eSPI   tft;
TFT_eSprite fb(&tft);

static int currentBrightness = 255;

void display_init() {
    // Инициализируем только железо — без создания спрайта.
    // Спрайт создаётся позже через display_create_sprite()
    // чтобы main.cpp успел показать экран загрузки.
    Serial.println("[DISPLAY] Инициализация...");
    pinMode(PIN_BL, OUTPUT);
    display_brightness(SETTINGS_BL_DEFAULT);
    tft.init();
    tft.setRotation(0);
    tft.fillScreen(COL_BLACK);
    Serial.printf("[DISPLAY] OK. %dx%d\n", SCR_W, SCR_H);
}

void display_create_sprite() {
    fb.createSprite(SCR_W, SCR_H);
    fb.setSwapBytes(true);
    fb.fillSprite(COL_BLACK);
    Serial.println("[DISPLAY] Спрайт создан");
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