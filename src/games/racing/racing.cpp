#include <Arduino.h>
#include <SD.h>
#include "racing.h"
#include "config.h"
#include "display.h"
#include "joystick.h"
#include "sdcard.h"

// ============================================================
//  racing.cpp — псевдо-3D гонки (OutRun style)
//
//  Техника рендеринга:
//    - Построчная растеризация (каждая линия = слой глубины)
//    - Перспективная проекция (дальние объекты уже и выше)
//    - Смещение по кривой трека
//    - Чередующиеся полосы разметки
//
//  Физика:
//    - Скорость влияет на чувствительность руля
//    - Выезд на траву = замедление
//    - Плавное управление поворотами
// ============================================================

// ───────────────────────────────────────────────────────────
//  КОНСТАНТЫ ИГРЫ
// ───────────────────────────────────────────────────────────

#define HORIZON_Y        100    // линия горизонта
#define VIEW_HEIGHT      (SCR_H - HORIZON_Y)  // высота зоны дороги
#define ROAD_WIDTH_NEAR  70     // ширина дороги внизу экрана (УМЕНЬШЕНО ВДВОЕ)
#define ROAD_WIDTH_FAR   20     // ширина дороги у горизонта
#define MAX_SPEED        200.0f // максимальная скорость
#define ACCEL            2.5f   // ускорение
#define BRAKE            5.0f   // торможение
#define FRICTION         0.8f   // трение при отпущенном газе
#define STEER_SPEED      4.0f   // скорость поворота руля
#define CURVE_CHANGE     0.03f  // скорость изменения кривизны
#define OFFROAD_DRAG     0.85f  // замедление на траве

// ───────────────────────────────────────────────────────────
//  ГЛОБАЛЬНЫЕ ПЕРЕМЕННЫЕ
// ───────────────────────────────────────────────────────────

static bool  isFinished     = false;
static float speed          = 0.0f;      // текущая скорость
static float distance       = 0.0f;      // пройденное расстояние
static float playerX        = 0.0f;      // позиция игрока (-100..100)
static float trackCurve     = 0.0f;      // текущая кривизна трека
static float targetCurve    = 0.0f;      // целевая кривизна (меняется случайно)
static float currentSteer   = 0.0f;      // угол руля (-1..1)
static uint32_t frameCounter = 0;        // счетчик кадров для анимации

// ───────────────────────────────────────────────────────────
//  ПАЛИТРА ЦВЕТОВ
// ───────────────────────────────────────────────────────────

static uint16_t c_sky, c_mount, c_roadD, c_roadL, c_grassD, c_grassL, c_curbR, c_curbW;

// ───────────────────────────────────────────────────────────
//  СПРАЙТЫ МАШИНЫ
// ───────────────────────────────────────────────────────────

struct CarSprite {
    uint16_t* data;   // буфер пикселей RGB565
    int width;
    int height;
};

static CarSprite spr_car_1;      // базовая анимация 1
static CarSprite spr_car_2;      // базовая анимация 2
static CarSprite spr_car_brake;  // торможение
static CarSprite spr_car_left;   // поворот влево
static CarSprite spr_car_right;  // поворот вправо

// ───────────────────────────────────────────────────────────
//  ЗАГРУЗКА СПРАЙТА
// ───────────────────────────────────────────────────────────

static bool loadCarSprite(const char* path, CarSprite& sprite) {
    sprite.data = nullptr;
    sprite.width = 0;
    sprite.height = 0;
    
    if (!sdcard_ready()) {
        Serial.printf("[RACING] SD карта не готова\n");
        return false;
    }
    
    File f = SD.open(path, FILE_READ);
    if (!f) {
        Serial.printf("[RACING] Файл не найден: %s\n", path);
        return false;
    }

    // Читаем заголовок: width(2) + height(2) в LITTLE-ENDIAN
    uint8_t header[4];
    if (f.read(header, 4) != 4) {
        f.close();
        return false;
    }
    
    uint16_t width  = header[0] | (header[1] << 8);
    uint16_t height = header[2] | (header[3] << 8);
    
    // Проверка разумных пределов
    if (width == 0 || height == 0 || width > 512 || height > 512) {
        Serial.printf("[RACING] Некорректный размер: %dx%d\n", width, height);
        f.close();
        return false;
    }
    
    // Выделяем память под пиксели
    size_t pixelBytes = width * height * 2;  // RGB565 = 2 байта на пиксель
    uint16_t* buf = (uint16_t*)malloc(pixelBytes);
    
    if (!buf) {
        Serial.printf("[RACING] Не хватает памяти для %s\n", path);
        f.close();
        return false;
    }
    
    // Читаем все пиксели (формат в файле: RGB565 BIG-ENDIAN)
    size_t bytesRead = f.read((uint8_t*)buf, pixelBytes);
    f.close();
    
    if (bytesRead != pixelBytes) {
        Serial.printf("[RACING] Неполное чтение: %d из %d байт\n", bytesRead, pixelBytes);
        free(buf);
        return false;
    }
    
    // КРИТИЧНО: Конвертируем big-endian → little-endian
    // потому что fb уже работает с setSwapBytes(true)
    size_t pixelCount = width * height;
    for (size_t i = 0; i < pixelCount; i++) {
        uint16_t pixel = buf[i];
        // Меняем байты местами: 0xAABB → 0xBBAA
        buf[i] = (pixel >> 8) | (pixel << 8);
    }
    
    // Сохраняем данные
    sprite.data = buf;
    sprite.width = width;
    sprite.height = height;
    
    Serial.printf("[RACING] ✓ %s: %dx%d (%d байт)\n", 
                  path, width, height, pixelBytes);
    return true;
}

// ───────────────────────────────────────────────────────────
//  ИНИЦИАЛИЗАЦИЯ
// ───────────────────────────────────────────────────────────

void racing_init() {
    Serial.println("[RACING] === СТАРТ ИГРЫ ===");
    
    // Сброс состояния
    isFinished    = false;
    speed         = 0.0f;
    distance      = 0.0f;
    playerX       = 0.0f;
    trackCurve    = 0.0f;
    targetCurve   = 0.0f;
    currentSteer  = 0.0f;
    frameCounter  = 0;

    // Загрузка спрайтов
    loadCarSprite("/car1.raw", spr_car_1);
    loadCarSprite("/car2.raw", spr_car_2);
    loadCarSprite("/carS.raw", spr_car_brake);
    loadCarSprite("/carL.raw", spr_car_left);
    loadCarSprite("/carR.raw", spr_car_right);

    // Инициализация палитры (OutRun style)
    c_sky    = fb.color565(212, 163, 115);  // персиковое небо
    c_mount  = fb.color565(169, 132, 103);  // коричневые горы
    c_roadD  = fb.color565(69, 69, 69);     // темный асфальт
    c_roadL  = fb.color565(77, 77, 77);     // светлый асфальт
    c_grassD = fb.color565(90, 140, 70);    // темная зеленая трава
    c_grassL = fb.color565(110, 170, 85);   // светлая зеленая трава
    c_curbR  = fb.color565(176, 48, 48);    // красный поребрик
    c_curbW  = fb.color565(224, 224, 224);  // белый поребрик
    
    Serial.println("[RACING] Готов к игре!");
}

// ───────────────────────────────────────────────────────────
//  ОСВОБОЖДЕНИЕ ПАМЯТИ
// ───────────────────────────────────────────────────────────

void racing_release() {
    if (spr_car_1.data)     { free(spr_car_1.data);     spr_car_1.data = nullptr; }
    if (spr_car_2.data)     { free(spr_car_2.data);     spr_car_2.data = nullptr; }
    if (spr_car_brake.data) { free(spr_car_brake.data); spr_car_brake.data = nullptr; }
    if (spr_car_left.data)  { free(spr_car_left.data);  spr_car_left.data = nullptr; }
    if (spr_car_right.data) { free(spr_car_right.data); spr_car_right.data = nullptr; }
    Serial.println("[RACING] Память освобождена");
}

// ───────────────────────────────────────────────────────────
//  ОТРИСОВКА СПРАЙТА С ПРОЗРАЧНОСТЬЮ
// ───────────────────────────────────────────────────────────

// Рисует спрайт пиксель за пикселем, пропуская ЧИСТЫЙ белый цвет
// RGB(255,255,255) → RGB565 = 0xFFFF
// Это убирает белый фон из конвертированных PNG
static void drawSpriteTransparent(int x, int y, int w, int h, uint16_t* data) {
    // Ключевой цвет - ТОЛЬКО чистый белый RGB565 = 0xFFFF
    // R=31 (11111), G=63 (111111), B=31 (11111)
    const uint16_t WHITE = 0xFFFF;
    
    for (int py = 0; py < h; py++) {
        for (int px = 0; px < w; px++) {
            int screenX = x + px;
            int screenY = y + py;
            
            // Проверка границ экрана
            if (screenX < 0 || screenX >= SCR_W || screenY < 0 || screenY >= SCR_H) {
                continue;
            }
            
            uint16_t pixel = data[py * w + px];
            
            // Рисуем всё кроме чистого белого
            if (pixel != WHITE) {
                fb.drawPixel(screenX, screenY, pixel);
            }
        }
    }
}

// ───────────────────────────────────────────────────────────
//  ПРОВЕРКА ЗАВЕРШЕНИЯ
// ───────────────────────────────────────────────────────────

bool racing_finished() {
    return isFinished;
}

// ───────────────────────────────────────────────────────────
//  ОБНОВЛЕНИЕ ЛОГИКИ
// ───────────────────────────────────────────────────────────

void racing_update() {
    frameCounter++;
    
    // ═══ ВЫХОД В МЕНЮ ═══
    if (joystick_just_pressed(BTN_SW6)) {
        isFinished = true;
        return;
    }

    // ═══ УСКОРЕНИЕ / ТОРМОЖЕНИЕ ═══
    bool isAccel = joystick_held(BTN_SW2);  // газ
    bool isBrake = joystick_held(BTN_SW1);  // тормоз
    
    if (isBrake) {
        // Активное торможение
        speed -= BRAKE;
    } else if (isAccel) {
        // Газ в пол
        speed += ACCEL;
    } else {
        // Естественное замедление
        speed *= FRICTION;
    }
    
    // Ограничение максимальной скорости
    float maxSpeed = MAX_SPEED;
    
    // Если машина сильно сместилась от центра → снижаем скорость
    if (abs(playerX) > 40.0f) {
        speed *= 0.95f;  // штраф за езду по краю
        maxSpeed = 60.0f;
    }
    
    speed = constrain(speed, 0.0f, maxSpeed);
    
    // Обновляем пройденное расстояние
    distance += speed * 0.01f;

    // ═══ УПРАВЛЕНИЕ РУЛЁМ ═══
    int joyInput = joystick_axis_x();  // -1 (влево), 0 (центр), 1 (вправо)
    
    if (joyInput != 0 && speed > 5.0f) {
        // Плавное изменение угла руля
        float targetSteer = (float)joyInput;
        currentSteer += (targetSteer - currentSteer) * 0.3f;
        
        // Чувствительность зависит от скорости
        float steerPower = STEER_SPEED * (speed / MAX_SPEED);
        playerX += currentSteer * steerPower;
    } else {
        // Руль возвращается в центр
        currentSteer *= 0.8f;
    }
    
    // ═══ ВЛИЯНИЕ ТРЕКА НА ПОЗИЦИЮ ═══
    // Машину "сносит" по направлению поворота (уменьшено для узкой дороги)
    if (speed > 20.0f) {
        playerX -= trackCurve * (speed * 0.015f);
    }
    
    // Ограничение позиции (машина не может уехать за пределы экрана)
    playerX = constrain(playerX, -100.0f, 100.0f);
    
    // Проверка: машина на траве? (дорога узкая, порог уменьшен)
    if (abs(playerX) > 30.0f) {
        speed *= OFFROAD_DRAG;  // замедление на траве
    }

    // ═══ ГЕНЕРАЦИЯ ПОВОРОТОВ ═══
    // Случайно меняем целевую кривизну трека
    if (random(100) < 3) {  // 3% шанс каждый кадр
        targetCurve = ((float)random(-100, 100)) / 80.0f;
    }
    
    // Плавное изменение кривизны
    trackCurve += (targetCurve - trackCurve) * CURVE_CHANGE;
}

// ───────────────────────────────────────────────────────────
//  ОТРИСОВКА КАДРА
// ───────────────────────────────────────────────────────────

void racing_draw() {
    // ═══ ФОН: НЕБО ═══
    fb.fillRect(0, 0, SCR_W, HORIZON_Y, c_sky);
    
    // ═══ ГОРЫ (параллакс) ═══
    int mountainShift = (int)(trackCurve * 18.0f) % 80;  // уменьшено под узкую дорогу
    
    // Три треугольника для имитации горной цепи
    fb.fillTriangle(
        0 + mountainShift, HORIZON_Y,
        30 + mountainShift, HORIZON_Y - 40,
        70 + mountainShift, HORIZON_Y,
        c_mount
    );
    fb.fillTriangle(
        60 + mountainShift, HORIZON_Y,
        110 + mountainShift, HORIZON_Y - 30,
        160 + mountainShift, HORIZON_Y,
        c_mount
    );
    fb.fillTriangle(
        140 + mountainShift, HORIZON_Y,
        180 + mountainShift, HORIZON_Y - 35,
        240 + mountainShift, HORIZON_Y,
        c_mount
    );

    // ═══ ДОРОГА (построчная растеризация) ═══
    for (int scanline = 0; scanline < VIEW_HEIGHT; scanline++) {
        int screenY = HORIZON_Y + scanline;
        
        // Перспективный коэффициент (0.0 = горизонт, 1.0 = низ экрана)
        float depth = (float)scanline / VIEW_HEIGHT;
        float depthSquared = depth * depth;  // квадратичная перспектива
        
        // Ширина дороги на этой глубине
        int roadWidth = ROAD_WIDTH_FAR + (int)(depthSquared * (ROAD_WIDTH_NEAR - ROAD_WIDTH_FAR));
        
        // Расстояние от камеры (для анимации разметки)
        float worldZ = 300.0f / (depth + 0.01f);
        float worldDistance = distance + worldZ;
        
        // Чередующиеся полосы (эффект "бегущей" разметки)
        int stripeIndex = (int)(worldDistance / 8.0f);  // период полос
        bool isDarkStripe = (stripeIndex % 2) == 0;
        
        // ═══ СМЕЩЕНИЕ ПО КРИВОЙ ═══
        // Дальние участки меньше смещаются (обратная перспектива)
        float curveFactor = 1.0f - depth;
        float horizontalShift = trackCurve * curveFactor * 60.0f;  // уменьшено для узкой дороги
        
        // Центр дороги на экране
        int roadCenterX = (SCR_W / 2) + (int)horizontalShift - (int)(playerX * depth);
        
        // Границы дороги
        int roadLeft  = roadCenterX - (roadWidth / 2);
        int roadRight = roadCenterX + (roadWidth / 2);
        
        // Ширина поребрика (пропорционально ширине дороги)
        int curbWidth = max(2, (int)(roadWidth * 0.12f));
        
        // ═══ ВЫБОР ЦВЕТОВ ═══
        uint16_t grassColor = isDarkStripe ? c_grassD : c_grassL;
        uint16_t roadColor  = isDarkStripe ? c_roadD  : c_roadL;
        uint16_t curbColor  = isDarkStripe ? c_curbR  : c_curbW;
        
        // ═══ ОТРИСОВКА СЛОЯ ═══
        
        // Левая трава
        if (roadLeft - curbWidth > 0) {
            fb.drawFastHLine(0, screenY, roadLeft - curbWidth, grassColor);
        }
        
        // Левый поребрик
        if (roadLeft > 0) {
            int curbStart = max(0, roadLeft - curbWidth);
            int curbLen   = min(curbWidth, roadLeft);
            fb.drawFastHLine(curbStart, screenY, curbLen, curbColor);
        }
        
        // Асфальт
        int roadStart = max(0, roadLeft);
        int roadLen   = min(roadWidth, SCR_W - roadStart);
        fb.drawFastHLine(roadStart, screenY, roadLen, roadColor);
        
        // Правый поребрик
        if (roadRight < SCR_W) {
            int curbLen = min(curbWidth, SCR_W - roadRight);
            fb.drawFastHLine(roadRight, screenY, curbLen, curbColor);
        }
        
        // Правая трава
        int grassStart = roadRight + curbWidth;
        if (grassStart < SCR_W) {
            fb.drawFastHLine(grassStart, screenY, SCR_W - grassStart, grassColor);
        }
        
        // ═══ ЦЕНТРАЛЬНАЯ РАЗМЕТКА ═══
        if (isDarkStripe) {
            int stripeWidth = max(1, (int)(roadWidth * 0.06f));
            int stripeX = roadCenterX - (stripeWidth / 2);
            fb.drawFastHLine(stripeX, screenY, stripeWidth, COL_WHITE);
        }
    }

    // ═══ ВЫБОР СПРАЙТА МАШИНЫ ═══
    CarSprite* activeSprite = nullptr;
    
    // Приоритет отображения: руль > тормоз > анимация езды
    if (abs(currentSteer) > 0.3f) {
        // Руль повернут
        if (currentSteer < 0) {
            activeSprite = &spr_car_left;
        } else {
            activeSprite = &spr_car_right;
        }
    } else if (joystick_held(BTN_SW1) || speed < 3.0f) {
        // Торможение или почти остановка
        activeSprite = &spr_car_brake;
    } else {
        // Обычная езда — чередуем кадры анимации
        if (speed > 30.0f) {
            // Быстрая анимация
            int animFrame = (frameCounter / 5) % 2;
            activeSprite = (animFrame == 0) ? &spr_car_1 : &spr_car_2;
        } else {
            // Медленная езда — только первый кадр
            activeSprite = &spr_car_1;
        }
    }

    // ═══ ОТРИСОВКА МАШИНЫ ═══
    if (activeSprite != nullptr && activeSprite->data != nullptr) {
        int carX = (SCR_W / 2) - (activeSprite->width / 2);
        int carY = SCR_H - activeSprite->height - 12;
        
        // Тень под машиной
        fb.fillEllipse(
            SCR_W / 2, 
            carY + activeSprite->height - 6, 
            activeSprite->width / 2 - 3, 
            8, 
            fb.color565(0, 0, 0)
        );
        
        // Рисуем спрайт с прозрачностью (пропускаем белые пиксели)
        drawSpriteTransparent(carX, carY, activeSprite->width, activeSprite->height, 
                              activeSprite->data);
        
    } else {
        // ═══ ФОЛБЭК: простая машина если спрайты не загрузились ═══
        int carW = 36, carH = 20;
        int carX = (SCR_W / 2) - (carW / 2);
        int carY = SCR_H - 45;
        
        // Тень
        fb.fillEllipse(SCR_W / 2, carY + carH + 2, carW / 2 - 2, 8, COL_BLACK);
        
        // Корпус
        fb.fillRect(carX, carY, carW, carH, COL_RED);
        
        // Крыша
        fb.fillRect(carX + 6, carY - 8, carW - 12, 8, fb.color565(160, 0, 0));
        
        // Лобовое стекло
        fb.fillRect(carX + 10, carY - 6, carW - 20, 6, fb.color565(60, 60, 80));
        
        // Фары (красные при торможении, серые обычно)
        uint16_t lightColor = (joystick_held(BTN_SW1) || speed < 5.0f) 
            ? fb.color565(255, 50, 50)   // стоп-сигналы
            : fb.color565(80, 80, 80);   // обычные габариты
        
        fb.fillRect(carX + 2, carY + 5, 10, 5, lightColor);
        fb.fillRect(carX + carW - 12, carY + 5, 10, 5, lightColor);
    }

    // ═══ HUD (интерфейс) ═══
    fb.setTextDatum(TL_DATUM);
    fb.setTextColor(COL_WHITE, COL_BLACK);
    
    // Спидометр
    char speedText[16];
    sprintf(speedText, "%d km/h", (int)speed);
    fb.drawString(speedText, 6, 6);
    
    // Расстояние
    char distText[16];
    sprintf(distText, "%d m", (int)distance);
    fb.setTextDatum(TR_DATUM);
    fb.drawString(distText, SCR_W - 6, 6);
    
    // Индикатор газа (прогресс-бар)
    if (joystick_held(BTN_SW2)) {
        int barWidth = (int)((speed / MAX_SPEED) * 60.0f);
        fb.fillRect(6, SCR_H - 14, barWidth, 8, COL_GREEN);
        fb.drawRect(6, SCR_H - 14, 60, 8, COL_WHITE);
    }
}