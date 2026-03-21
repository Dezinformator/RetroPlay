#include <Arduino.h>
#include "joystick.h"
#include "config.h"

// ============================================================
//  joystick.cpp — K845037 + аналоговый джойстик (ось Y)
//
//  Автокалибровка при старте: усредняем JOY_CALIB_SAMPLES
//  замеров и запоминаем как "центр". Все последующие чтения
//  вычитают это смещение — убирает механический дрейф.
// ============================================================

static Button currBtn    = BTN_NONE;
static Button prevBtn    = BTN_NONE;
static Button rawBtn     = BTN_NONE;   // сырое значение без фильтра
static int    holdFrames = 0;          // сколько кадров держится текущая кнопка
static int    axisX     = 0;
static int    axisY     = 0;      // ось X джойстика (для меню)
static int    joyCenter  = 2048;  // центр оси Y (откалиброван)
static int    joyCenterX = 2048;  // центр оси X (откалиброван)

void joystick_init() {
    // K845037 — аналоговый вход
    pinMode(JOY_PIN, INPUT);
    analogSetAttenuation(ADC_11db);
    analogSetWidth(12);

    // Джойстик — оси (аналог)
    pinMode(JOY_Y_PIN, INPUT);
    pinMode(JOY_X_PIN, INPUT);

    // Джойстик — кнопка
    pinMode(JOY_BTN_PIN, INPUT_PULLUP);

    // ── Автокалибровка центров обеих осей ──
    delay(80);
    long sumY = 0, sumX = 0;
    for (int i = 0; i < JOY_CALIB_SAMPLES; i++) {
        sumY += analogRead(JOY_Y_PIN);
        sumX += analogRead(JOY_X_PIN);
        delay(2);
    }
    joyCenter  = (int)(sumY / JOY_CALIB_SAMPLES);
    joyCenterX = (int)(sumX / JOY_CALIB_SAMPLES);
    Serial.printf("[JOY] Центр Y: %d  Центр X: %d\n", joyCenter, joyCenterX);
}

void joystick_read() {
    // ── K845037: 5 замеров для надёжности ──
    int kVal = (analogRead(JOY_PIN) + analogRead(JOY_PIN) +
                analogRead(JOY_PIN) + analogRead(JOY_PIN) +
                analogRead(JOY_PIN)) / 5;

    Button kBtn = BTN_NONE;
    if      (kVal >= JOY_NONE_MIN) kBtn = BTN_NONE;
    else if (kVal >= JOY_SW5_MIN)  kBtn = BTN_SW5;
    else if (kVal >= JOY_SW4_MIN)  kBtn = BTN_SW4;
    else if (kVal >= JOY_SW3_MIN)  kBtn = BTN_SW3;
    else if (kVal >= JOY_SW2_MIN)  kBtn = BTN_SW2;
    else                           kBtn = BTN_SW1;

    // ── Кнопка джойстика (SW6) ──
    bool joyBtn = (digitalRead(JOY_BTN_PIN) == LOW);

    Button newRaw;
    if      (joyBtn)           newRaw = BTN_SW6;
    else if (kBtn != BTN_NONE) newRaw = kBtn;
    else                       newRaw = BTN_NONE;

    // ── Фильтр стабильности: кнопка засчитывается только если
    //    удерживается >= 2 кадра. Быстрые тапы всё равно работают
    //    (регистрируются на 2-й кадр), но однокадровые шумовые
    //    выбросы ADC между SW2 и SW3 отфильтровываются.
    if (newRaw == rawBtn) {
        holdFrames++;
    } else {
        rawBtn     = newRaw;
        holdFrames = 0;
    }

    prevBtn = currBtn;
    if (holdFrames >= 2 || newRaw == BTN_NONE) {
        currBtn = newRaw;
    }

    // ── Ось Y — движение корабля ──
    int yRaw = (analogRead(JOY_Y_PIN) + analogRead(JOY_Y_PIN)) / 2;
    int yDelta = yRaw - joyCenter;
    if      (yDelta < -JOY_DEADZONE) axisX = JOY_INVERT_Y ? -1 :  1;
    else if (yDelta >  JOY_DEADZONE) axisX = JOY_INVERT_Y ?  1 : -1;
    else                              axisX = 0;

    // ── Ось X — навигация в меню ──
    int xRaw = (analogRead(JOY_X_PIN) + analogRead(JOY_X_PIN)) / 2;
    int xDelta = xRaw - joyCenterX;
    if      (xDelta < -JOY_DEADZONE) axisY = -1;
    else if (xDelta >  JOY_DEADZONE) axisY =  1;
    else                              axisY =  0;
}

bool joystick_held(Button btn) {
    return currBtn == btn;
}

bool joystick_just_pressed(Button btn) {
    return (currBtn == btn) && (prevBtn != btn);
}

int joystick_axis_x() {
    return axisX;
}

// Ось X джойстика → навигация в меню: -1=вверх, 0=центр, 1=вниз
int joystick_axis_y() {
    return -axisY;
}