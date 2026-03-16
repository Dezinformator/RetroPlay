#include "display.h"
#include "config.h"

// Определяем глобальные объекты (объявлены как extern в display.h)
TFT_eSPI   tft;
TFT_eSprite fb(&tft);

void display_init() {
    Serial.println("[DISPLAY] Инициализация...");

    // Подсветка на полную яркость
    pinMode(PIN_BL, OUTPUT);
    analogWrite(PIN_BL, 255);

    tft.init();
    tft.setRotation(0);          // портретная ориентация (170 wide, 320 tall)
    tft.fillScreen(COL_BLACK);

    // Создаём фреймбуфер на весь экран
    // 170 * 320 * 2 байта = 108 800 байт (~106KB) — влезает в 520KB ESP32
    fb.createSprite(SCR_W, SCR_H);
    fb.setSwapBytes(true);       // правильный порядок байт для RGB565
    fb.fillSprite(COL_BLACK);

    Serial.printf("[DISPLAY] OK. Фреймбуфер: %dx%d\n", SCR_W, SCR_H);
}

void display_flush() {
    // Отправляем весь фреймбуфер на дисплей одним SPI-пакетом
    fb.pushSprite(0, 0);
}

void display_brightness(uint8_t val) {
    analogWrite(PIN_BL, val);
}
