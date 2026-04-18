#include <Arduino.h>
#include <SD.h>
#include "menu.h"
#include "config.h"
#include "joystick.h"
#include "display.h"
#include "audio.h"     // общий модуль для громкости
#include "sdcard.h"

#include "a_stamper.h"
#include "BubbleSans.h"

// ============================================================
//  menu.cpp — главное меню с двумя играми
//
//  Список игр:
//    0 = SIRIUS   (Galaga-клон)
//    1 = TETRIS
//    2 = SETTINGS
//
//  Производительность:
//    Пока активно меню — удаляем спрайт fb (освобождает 108KB).
//    Загружаем menu_bg.raw в этот освободившийся буфер.
//    Каждый кадр: один pushImage(весь экран) — мгновенно.
//    При выходе из меню — пересоздаём спрайт для игры.
// ============================================================

static uint16_t* bgBuf   = nullptr;
static bool      bgReady = false;

// Загружаем raw-файл в bgBuf
static bool loadBg() {
    if (!sdcard_ready()) { Serial.println("[MENU] SD не готова"); return false; }

    File f = SD.open("/menu_bg.raw", FILE_READ);
    if (!f) { Serial.println("[MENU] /menu_bg.raw не найден"); return false; }

    size_t fileSize = f.size();
    Serial.printf("[MENU] menu_bg.raw: %d bytes\n", fileSize);

    // Освобождаем спрайт — берём его память под буфер
    fb.deleteSprite();

    bgBuf = (uint16_t*)malloc(fileSize);
    if (!bgBuf) {
        Serial.println("[MENU] malloc для bgBuf провалился, пробуем PSRAM");
        bgBuf = (uint16_t*)ps_malloc(fileSize);
    }
    if (!bgBuf) {
        Serial.println("[MENU] Нет памяти для bgBuf");
        f.close();
        fb.createSprite(SCR_W, SCR_H);
        fb.setSwapBytes(true);
        return false;
    }

    f.read((uint8_t*)bgBuf, fileSize);
    f.close();

    bgReady = true;
    Serial.println("[MENU] Фон загружен в RAM — меню будет быстрым");
    return true;
}

static void drawBg() {
    if (bgReady && bgBuf) {
        tft.pushImage(0, 0, SCR_W, SCR_H, bgBuf);
    } else {
        tft.fillScreen(tft.color565(15, 10, 35));
    }
}

// ============================================================
//  Состояние
// ============================================================
enum MenuState { MENU_BOOT, MENU_MAIN, MENU_SETTINGS };

static MenuState state      = MENU_BOOT;
static int       selected   = 0;     // 0=SIRIUS, 1=TETRIS, 2=SETTINGS
static int       settingSel = 0;
static uint32_t  bootStart  = 0;
static uint32_t  frameNum   = 0;

static const uint32_t BOOT_MS    = 2000;
static const int      BLINK_RATE = 45;

// Количество пунктов в главном меню (игры + настройки)
#define MENU_ITEMS 5  // ИЗМЕНЕНО: SIRIUS, TETRIS, CORGI DASH, RACING, SETTINGS

// Выбранная игра для запуска
static int launchGame = -1;  // 0=Sirius, 1=Tetris

// Отслеживаем предыдущее состояние
static int       prevSelected   = -1;
static int       prevSettingSel = -1;
static int       prevBlink      = -1;
static MenuState prevState      = MENU_BOOT;

void menu_init() {
    audio_set_master_volume(SETTINGS_VOL_DEFAULT);
    display_brightness(SETTINGS_BL_DEFAULT);
    state      = MENU_BOOT;
    selected   = 0;
    launchGame = -1;
    bootStart  = millis();
    frameNum   = 0;
    prevSelected   = -1;
    prevSettingSel = -1;
    prevBlink      = -1;
    prevState      = MENU_BOOT;
    if (!bgReady) loadBg();
}

void menu_release() {
    if (bgBuf) { free(bgBuf); bgBuf = nullptr; bgReady = false; }
    fb.createSprite(SCR_W, SCR_H);
    fb.setSwapBytes(true);
    fb.fillSprite(0x0000);
    Serial.println("[MENU] Спрайт пересоздан для игры");
}

// Возвращает true → нужно запустить игру
// Используй menu_get_game() чтобы узнать какую именно
bool menu_update() {
    frameNum++;

    if (state == MENU_BOOT) {
        if (millis() - bootStart >= BOOT_MS) state = MENU_MAIN;
        return false;
    }

    static uint32_t lastNav = 0;
    int nav = joystick_axis_y();
    if (millis() - lastNav > 200 && nav != 0) {
        if (state == MENU_MAIN)
            selected   = constrain(selected + nav, 0, MENU_ITEMS - 1);
        else
            settingSel = constrain(settingSel + nav, 0, 1);
        lastNav = millis();
    }

    static uint32_t lastAdj = 0;
    if (state == MENU_SETTINGS && millis() - lastAdj > 100) {
        int adj = joystick_axis_x();
        if (adj != 0) {
            if (settingSel == 0)
                audio_set_master_volume(constrain(audio_get_master_volume() + adj * SETTINGS_STEP, 0, 255));
            else
                display_brightness(constrain(display_get_brightness() + adj * SETTINGS_STEP, 0, 255));
            lastAdj = millis();
        }
    }

     if (joystick_just_pressed(BTN_SW6)) {
        if (state == MENU_MAIN) {
            if (selected == 0) {
                // Запуск SIRIUS
                launchGame = 0;
                return true;
            } else if (selected == 1) {
                // Запуск TETRIS
                launchGame = 1;
                return true;
            } else if (selected == 2) {
                // Запуск CORGI DASH
                launchGame = 2;
                return true;
            } else if (selected == 3) { // ДОБАВЛЕНО
                // Запуск RACING
                launchGame = 3;
                return true;
            } else {
                // SETTINGS
                state = MENU_SETTINGS;
                settingSel = 0;
            }
        } else {
            state = MENU_MAIN;
        }
    }

    // Любая кнопка K845037 — выход из настроек
    if (state == MENU_SETTINGS &&
        (joystick_just_pressed(BTN_SW1) || joystick_just_pressed(BTN_SW2) ||
         joystick_just_pressed(BTN_SW3) || joystick_just_pressed(BTN_SW4)))
        state = MENU_MAIN;

    return false;
}

// Какую игру запускать: 0=Sirius, 1=Tetris
int menu_get_game() {
    return launchGame;
}

void menu_draw() {
    if (state == MENU_BOOT) {
        if (prevState != MENU_BOOT) return;
        drawBg();
        prevState = MENU_BOOT;
        return;
    }

    int blink = ((frameNum / BLINK_RATE) % 2);

    bool needRedraw = (state       != prevState)      ||
                      (selected    != prevSelected)   ||
                      (settingSel  != prevSettingSel) ||
                      (blink       != prevBlink);

    if (!needRedraw) return;

    prevState      = state;
    prevSelected   = selected;
    prevSettingSel = settingSel;
    prevBlink      = blink;

    drawBg();

    bool blinkOn = (blink == 0);

    if (state == MENU_MAIN) {
        // Пункты меню: SIRIUS, TETRIS, CORGI DASH, SETTINGS
        // Позиции Y подобраны под фон menu_bg.raw
        struct { const char* name; int y; bool useStamper; } items[] = {
            { "SIRIUS",     190, true  }, // Слегка подняли, чтобы вместить всё
            { "TETRIS",     215, false },
            { "CORGI",      240, false }, // Сократил название, чтобы не ломать верстку
            { "RACING",     265, false }, // ДОБАВЛЕНО
            { "SETTINGS",   290, false },
        };

        for (int i = 0; i < MENU_ITEMS; i++) {
            bool isSelected = (i == selected);
            uint16_t col = isSelected ? (blinkOn ? TFT_YELLOW : TFT_BLACK) : TFT_WHITE;

            if (items[i].useStamper) {
                tft.loadFont(a_stamper);
            } else {
                tft.loadFont(BubbleSans);
            }
            tft.setTextDatum(MC_DATUM);
            tft.setTextColor(col);
            tft.drawString(items[i].name, SCR_W / 2, items[i].y);
            tft.unloadFont();
        }

    } else {
        // Экран настроек
        tft.loadFont(BubbleSans);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(TFT_WHITE);
        tft.drawString("SETTINGS", SCR_W / 2, 220);

        const char* labels[] = { "VOLUME", "BRIGHTNESS" };
        int vals[] = { audio_get_master_volume(), display_get_brightness() };
        for (int i = 0; i < 2; i++) {
            tft.setTextColor(i == settingSel ? (blinkOn ? TFT_YELLOW : TFT_BLACK) : TFT_WHITE);
            tft.setTextDatum(TL_DATUM);
            tft.drawString(labels[i], 18, 252 + i * 30);
            tft.setTextDatum(TR_DATUM);
            tft.drawNumber(vals[i], SCR_W - 18, 252 + i * 30);
        }
        tft.setTextColor(TFT_LIGHTGREY);
        tft.setTextDatum(MC_DATUM);
        tft.drawString("SW6 - BACK", SCR_W / 2, 310);
        tft.unloadFont();
    }
}