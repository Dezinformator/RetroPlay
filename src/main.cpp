#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "joystick.h"
#include "sdcard.h"
#include "audio.h"
#include "sirius.h"
#include "menu.h"

// ============================================================
//  main.cpp — теперь запускает консольное меню
// ============================================================

static unsigned long lastFrameTime = 0;
static bool inMenu = true;

void setup() {
    Serial.begin(115200);
    Serial.println("\n=== SIRIUS ESP32 CONSOLE ===");

    randomSeed(analogRead(35));

    display_init();
    joystick_init();
    sdcard_init();
    audio_init();

    menu_init();                     // ← вместо game_init()

    Serial.println("=== ГОТОВО К МЕНЮ ===");
    lastFrameTime = millis();
}

void loop() {
    unsigned long now = millis();
    if (now - lastFrameTime >= FRAME_MS) {
        lastFrameTime = now;

        joystick_read();

        if (inMenu) {
            if (menu_update()) {         // true = выбрана Игра SIRIUS
                game_init();
                inMenu = false;
            }
            menu_draw();
        } else {
            game_update();
            game_draw();
        }
        display_flush();
    }
    yield();
}