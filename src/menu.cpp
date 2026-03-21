#include <Arduino.h>
#include "menu.h"
#include "config.h"
#include "joystick.h"
#include "display.h"
#include "audio.h"

// Шрифты
#include "a_stamper.h"      // для заголовка РЕТРО ПЛЕЙ
#include "BubbleSans.h"            // для пунктов меню, настроек и т.д.

enum MenuState { BOOT_ANIMATION, MAIN_MENU, SETTINGS_MENU };

static MenuState currentState = BOOT_ANIMATION;
static int menuSelected = 0;
static int settingsSelected = 0;

const char* menuOptions[2]    = {"Сириус", "Настройки"};
const char* settingLabels[2]  = {"Громкость:", "Яркость:"};

static unsigned long animStart = 0;
static const unsigned long ANIM_DURATION_MS = 3000;

void menu_init() {
    audio_set_volume(SETTINGS_VOL_DEFAULT);
    display_brightness(SETTINGS_BL_DEFAULT);

    animStart = millis();
    currentState = BOOT_ANIMATION;

    Serial.println("[MENU] Анимация + шрифты");
}

bool menu_update() {
    if (currentState == BOOT_ANIMATION) {
        unsigned long elapsed = millis() - animStart;
        if (elapsed >= ANIM_DURATION_MS) {
            currentState = MAIN_MENU;
        }
        return false;
    }

    int axisNav = joystick_axis_y();
    int axisAdj = joystick_axis_x();

    // if (currentState == SETTINGS_MENU) {
    //     axisNav = -axisNav;
    //     axisAdj = -axisAdj;
    // }

    static unsigned long lastNav = 0;
    if (millis() - lastNav > 200 && axisNav != 0) {
        if (currentState == MAIN_MENU) {
            menuSelected = constrain(menuSelected + axisNav, 0, 1);
        } else {
            settingsSelected = constrain(settingsSelected + axisNav, 0, 1);
        }
        lastNav = millis();
    }

    static unsigned long lastAdj = 0;
    if (currentState == SETTINGS_MENU && millis() - lastAdj > 100 && axisAdj != 0) {
        if (settingsSelected == 0) {
            int cur = audio_get_volume();
            int newv = constrain(cur + axisAdj * SETTINGS_STEP, 0, 255);
            if (newv != cur) audio_set_volume(newv);
        } else {
            int cur = display_get_brightness();
            int newb = constrain(cur + axisAdj * SETTINGS_STEP, 0, 255);
            if (newb != cur) display_brightness(newb);
        }
        lastAdj = millis();
    }

    if (currentState == MAIN_MENU && joystick_just_pressed(BTN_SW6)) {
        if (menuSelected == 0) return true;
        currentState = SETTINGS_MENU;
        settingsSelected = 0;
    }

    if (currentState == SETTINGS_MENU) {
        if (joystick_just_pressed(BTN_SW1) || joystick_just_pressed(BTN_SW2) ||
            joystick_just_pressed(BTN_SW3) || joystick_just_pressed(BTN_SW4) ||
            joystick_just_pressed(BTN_SW5)) {
            currentState = MAIN_MENU;
        }
    }

    return false;
}

void menu_draw() {
    if (currentState == BOOT_ANIMATION) {
        unsigned long elapsed = millis() - animStart;
        if (elapsed > ANIM_DURATION_MS) elapsed = ANIM_DURATION_MS;

        float t = (float)elapsed / ANIM_DURATION_MS;

        uint8_t bgVal  = (uint8_t)(255 * (1.0f - t));
        uint8_t txtVal = (uint8_t)(255 * t);

        uint16_t bgColor   = tft.color565(bgVal, bgVal, bgVal);
        uint16_t textColor = tft.color565(txtVal, txtVal, txtVal);

        fb.fillSprite(bgColor);

        fb.loadFont(a_stamper);

        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(textColor);

        fb.drawString("РЕТРО", SCR_W / 2, 80);
        fb.drawString("ПЛЕЙ",  SCR_W / 2, 135);

        fb.unloadFont();
    }
    else {
        fb.fillSprite(COL_BLACK);

        // Заголовок главного меню — жирный/курсивный 24pt
        fb.loadFont(a_stamper);
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_WHITE);

        fb.drawString("РЕТРО", SCR_W / 2, 80);
        fb.drawString("ПЛЕЙ",  SCR_W / 2, 135);

        fb.unloadFont();

        // Остальной текст — 14pt
        fb.loadFont(BubbleSans);
        fb.setTextDatum(MC_DATUM);

        if (currentState == MAIN_MENU) {
            for (int i = 0; i < 2; i++) {
                uint16_t col = (i == menuSelected) ? COL_YELLOW : COL_WHITE;
                fb.setTextColor(col);
                int y = 210 + i * 50;
                fb.drawString(menuOptions[i], SCR_W / 2, y);
            }
        }
        else {  // SETTINGS_MENU
            fb.setTextDatum(MC_DATUM);
            fb.drawString("НАСТРОЙКИ", SCR_W / 2, 60);

            fb.setTextDatum(TL_DATUM);
            for (int i = 0; i < 2; i++) {
                uint16_t col = (i == settingsSelected) ? COL_YELLOW : COL_WHITE;
                fb.setTextColor(col);
                int y = 140 + i * 55;
                fb.drawString(settingLabels[i], 35, y);

                String val = String(i == 0 ? audio_get_volume() : display_get_brightness());
                fb.drawString(val, 150, y);
            }

            fb.setTextColor(COL_LTGRAY);
            fb.setTextDatum(MC_DATUM);
            fb.drawString("Ретро Плей v1.1)", SCR_W / 2, 285);
        }

        fb.unloadFont();
    }
}