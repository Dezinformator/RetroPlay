#pragma once

// ============================================================
//  joystick.h — два устройства ввода:
//
//  1. K845037 (аналоговый резисторный делитель, JOY_PIN)
//     SW1 = заряженный выстрел  (ADC~0)
//     SW2 = обычный огонь       (ADC~379)
//     SW3 = щит                 (ADC~1039)
//     SW4 = лазер               (ADC~1663)
//     SW5 = резерв              (ADC~2531) — заглушка, ждёт назначения
//
//  2. Аналоговый джойстик
//     Ось Y (JOY_Y_PIN) = движение корабля
//     Ось X (JOY_X_PIN) = навигация в меню
//     Кнопка (JOY_BTN_PIN) = SW6 — Start / Pause
// ============================================================

enum Button {
    BTN_NONE = 0,
    BTN_SW1,   // заряженный выстрел  (K845037, ADC~0)
    BTN_SW2,   // обычный огонь       (K845037, ADC~379)
    BTN_SW3,   // щит                 (K845037, ADC~1039)
    BTN_SW4,   // лазер               (K845037, ADC~1663)
    BTN_SW5,   // резерв              (K845037, ADC~2531)
    BTN_SW6    // Start / Pause       (кнопка джойстика, цифровой пин)
};

void joystick_init();
void joystick_read();
bool joystick_held(Button btn);
bool joystick_just_pressed(Button btn);
int  joystick_axis_x();   // ось Y джойстика → движение корабля
int  joystick_axis_y();   // ось X джойстика → навигация в меню