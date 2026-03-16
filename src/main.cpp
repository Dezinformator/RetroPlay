#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "joystick.h"
#include "sdcard.h"
#include "audio.h"
#include "sirius.h"

// ============================================================
//  main.cpp — точка входа
//  Здесь только инициализация и игровой цикл с фиксированным FPS.
//  Вся логика — в sirius.cpp, вся графика — в display.cpp + sprites.cpp
// ============================================================

static unsigned long lastFrameTime = 0;

void setup() {
    Serial.begin(115200);
    Serial.println("\n=== SIRIUS ESP32 ===");

    // Случайный сид от плавающего аналогового пина
    randomSeed(analogRead(35));

    // Инициализируем все модули по порядку
    display_init();   // сначала дисплей — показывает статус
    joystick_init();
    sdcard_init();    // SD может не быть — продолжаем без неё
    audio_init();

    // Запускаем игру
    game_init();

    Serial.println("=== ГОТОВО К ИГРЕ ===");
    lastFrameTime = millis();
}

void loop() {
    unsigned long now = millis();

    // Фиксированный игровой цикл — TARGET_FPS кадров в секунду
    if (now - lastFrameTime >= FRAME_MS) {
        lastFrameTime = now;

        joystick_read();   // обновляем состояние кнопок
        game_update();     // шаг игровой логики
        game_draw();       // рисуем в фреймбуфер
        display_flush();   // отправляем фреймбуфер на дисплей
    }

    // Небольшая уступка другим задачам FreeRTOS (watchdog и Wi-Fi стек)
    yield();
}
