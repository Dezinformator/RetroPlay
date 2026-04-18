#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "joystick.h"
#include "sdcard.h"
#include "audio.h"        // общий модуль I2S
#include "sirius.h"
#include "tetris.h"
#include "corgi_dash.h"
#include "racing.h"
#include "menu.h"
#include "wifi_upload.h"
#include "BubbleSans.h"

#if __has_include("config_wifi.h")
  #include <WiFi.h>
  #define WIFI_AVAILABLE 1
#else
  #define WIFI_AVAILABLE 0
#endif

// ============================================================
//  main.cpp — старт с экраном загрузки
// ============================================================

static unsigned long lastFrameTime = 0;
static bool inMenu     = true;
static int  activeGame = -1;   // 0 = Sirius, 1 = Tetris, 2 = Corgi Dash
static int  bootY      = 48;

// ── Экран загрузки ────────────────────────────────────────────

static void bootLog(const char* text, bool ok = true) {
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(ok ? 0x07E0 : 0xF800, 0x0000);
    tft.drawString(ok ? "OK" : "!!", 6, bootY);
    tft.setTextColor(0xC618, 0x0000);
    tft.drawString(text, 28, bootY);
    bootY += 18;
}

static void bootPending(const char* text) {
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0x4208, 0x0000);
    tft.drawString("..", 6, bootY);
    tft.setTextColor(0x7BEF, 0x0000);
    tft.drawString(text, 28, bootY);
}

static void bootPendingDone(const char* text, bool ok = true) {
    tft.fillRect(0, bootY, SCR_W, 17, 0x0000);
    bootLog(text, ok);
}

// ── Запуск выбранной игры ─────────────────────────────────────

static void startSelectedGame(int gameId) {
    menu_release();   // освобождает буфер фона, пересоздаёт спрайт
    activeGame = gameId;
    inMenu = false;

    if (gameId == 0) {
        Serial.println("[MAIN] Запуск: SIRIUS");
        game_init();
    } else if (gameId == 1) {
        Serial.println("[MAIN] Запуск: TETRIS");
        tetris_init();
    } else if (gameId == 2) {
        Serial.println("[MAIN] Запуск: CORGI DASH");
        corgi_init();
    } else if (gameId == 3) { // ДОБАВЛЕНО
        Serial.println("[MAIN] Запуск: RACING");
        racing_init();
    }
}

// ── Возврат в меню ────────────────────────────────────────────

static void returnToMenu() {
    Serial.println("[MAIN] Возврат в меню");
    if (activeGame == 1) tetris_release();
    if (activeGame == 2) corgi_release();
    if (activeGame == 3) racing_release();
    activeGame = -1;
    inMenu = true;
    menu_init();
}

// ── Setup ─────────────────────────────────────────────────────

void setup() {
    Serial.begin(115200);
    Serial.println("\n=== RETRO PLAY ESP32 CONSOLE ===");

    display_init();

    tft.loadFont(BubbleSans);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(0xFFE0, 0x0000);
    tft.drawString("RETRO PLAY", SCR_W / 2, 18);
    tft.unloadFont();
    tft.drawFastHLine(10, 32, SCR_W - 20, 0x2945);

    joystick_init();
    bootLog("JOYSTICK");

    bootPending("SD CARD");
    bool sdOk = sdcard_init();
    bootPendingDone("SD CARD", sdOk);

    bootPending("AUDIO");
    audio_init();  // ИСПРАВЛЕНО: было audio_init_i2s()
    bootPendingDone("AUDIO");

    bootPending("WIFI");
    wifi_upload_start();
    #if WIFI_AVAILABLE
    bool wifiOk = (WiFi.status() == WL_CONNECTED);
    if (wifiOk) {
        String wifiText = "WIFI  " + WiFi.localIP().toString();
        bootPendingDone(wifiText.c_str(), true);
    } else {
        bootPendingDone("WIFI  offline", false);
    }
    #else
    bootPendingDone("WIFI  disabled", false);
    #endif

    display_create_sprite();
    bootLog("DISPLAY");

    menu_init();
    bootLog("MENU");

    tft.drawFastHLine(10, bootY + 4, SCR_W - 20, 0x2945);
    tft.loadFont(BubbleSans);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(0x07E0, 0x0000);
    tft.drawString("READY", SCR_W / 2, bootY + 14);
    tft.unloadFont();

    Serial.println("=== ГОТОВО К МЕНЮ ===");
    delay(500);

    lastFrameTime = millis();
}

// ── Loop ──────────────────────────────────────────────────────

void loop() {
    unsigned long now = millis();
    if (now - lastFrameTime >= FRAME_MS) {
        lastFrameTime = now;
        joystick_read();
        wifi_upload_loop();

        if (inMenu) {
            // menu_update() вернёт true когда игрок выбрал игру
            if (menu_update()) {
                startSelectedGame(menu_get_game());
            } else {
                menu_draw();
            }
        } else {
            // Активная игра
            if (activeGame == 0) {
                game_update();
                game_draw();
                display_flush();
                if (game_wants_menu()) {   // SW5 на паузе → выход в главное меню
                    returnToMenu();
                }
            } else if (activeGame == 1) {
                tetris_update();
                tetris_draw();
                // Тетрис сигнализирует о конце → возврат в меню
                if (tetris_finished()) {
                    returnToMenu();
                }
            } else if (activeGame == 2) {
                corgi_update();
                corgi_draw();
                // Corgi Dash сигнализирует о конце → возврат в меню
                if (corgi_finished()) {
                    returnToMenu();
                }
            } else if (activeGame == 3) { // ДОБАВЛЕНО
                racing_update();
                racing_draw();
                display_flush();
                if (racing_finished()) {
                    returnToMenu();
                }
            }
        }
    }
    yield();
}
