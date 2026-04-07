#include <Arduino.h>
#include <SD.h>
#include "tetris.h"
#include "tetris_config.h"  // константы игры
#include "tetris_audio.h"
#include "display.h"
#include "joystick.h"
#include "sdcard.h"
#include "config.h"

// ============================================================
//  tetris.cpp — тетрис без спрайта
//
//  Стратегия отрисовки (как в меню):
//    - fb.deleteSprite() освобождает 108KB
//    - bgBuf загружается в эту же память
//    - tft.pushImage() рисует фон за один вызов
//    - Игровые элементы рисуются напрямую в tft поверх фона
//    - Перерисовываем только изменившиеся клетки (dirty флаги)
//      → нет мерцания, нет нужды в двойном буфере
//
//  FIX: pushImage из bgBuf для суб-прямоугольников —
//       bgBuf хранит полный экран 170×320, stride = SCR_W.
//       pushImage ожидает плоский блок w×h подряд.
//       pushBgRect() копирует построчно — артефактов нет.
//
//  FIX: prevGhostRow сохраняется явно, а не пересчитывается
//       по уже изменившемуся field[] — убраны артефакты призрака.
// ============================================================

// ===== РАЗМЕРЫ ПОЛЯ =====
#define TET_COLS        10
#define TET_ROWS        20
#define TET_CELL        12

#define TET_FIELD_X     14
#define TET_FIELD_Y     18

// ===== КООРДИНАТЫ ЭКРАНЧИКОВ =====
#define TET_NEXT_X      147
#define TET_NEXT_Y      32
#define TET_NEXT_W      23
#define TET_NEXT_H      24

#define TET_LVL_X       147
#define TET_LVL_Y       78
#define TET_LVL_W       23
#define TET_LVL_H       11

#define TET_LINES_X     148
#define TET_LINES_Y     106
#define TET_LINES_W     22
#define TET_LINES_H     11

#define TET_HI_X        14
#define TET_HI_Y        300
#define TET_HI_W        65
#define TET_HI_H        13

#define TET_SC_X        93
#define TET_SC_Y        300
#define TET_SC_W        66
#define TET_SC_H        13

// ===== СКОРОСТЬ =====
#define TET_FALL_FRAMES_BASE   30
#define TET_FALL_FRAMES_MIN     4
#define TET_SOFT_DROP_FRAMES    2
#define TET_LOCK_DELAY_FRAMES  15

// ===== ЦВЕТА БЛОКОВ =====
static const uint16_t BLOCK_COLOR[8] = {
    0x0000,  // 0 = пусто
    0x07FF,  // 1 = I — голубой
    0xFFE0,  // 2 = O — жёлтый
    0x780F,  // 3 = T — фиолетовый
    0x07E0,  // 4 = S — зелёный
    0xF800,  // 5 = Z — красный
    0x001F,  // 6 = J — синий
    0xFD20,  // 7 = L — оранжевый
};

// ===== ФОРМЫ ФИГУР =====
static const int8_t TETROMINOS[7][4][4][2] = {
    // 0: I
    {{{0,-1},{0,0},{0,1},{0,2}}, {{-1,0},{0,0},{1,0},{2,0}},
     {{1,-1},{1,0},{1,1},{1,2}}, {{-1,1},{0,1},{1,1},{2,1}}},
    // 1: O
    {{{0,0},{1,0},{0,1},{1,1}}, {{0,0},{1,0},{0,1},{1,1}},
     {{0,0},{1,0},{0,1},{1,1}}, {{0,0},{1,0},{0,1},{1,1}}},
    // 2: T
    {{{0,-1},{0,0},{1,0},{0,1}}, {{-1,0},{0,0},{1,0},{0,1}},
     {{0,-1},{-1,0},{0,0},{0,1}}, {{0,-1},{-1,0},{0,0},{1,0}}},
    // 3: S
    {{{0,0},{1,0},{-1,1},{0,1}}, {{0,-1},{0,0},{1,0},{1,1}},
     {{0,0},{1,0},{-1,1},{0,1}}, {{0,-1},{0,0},{1,0},{1,1}}},
    // 4: Z
    {{{-1,0},{0,0},{0,1},{1,1}}, {{1,-1},{0,0},{1,0},{0,1}},
     {{-1,0},{0,0},{0,1},{1,1}}, {{1,-1},{0,0},{1,0},{0,1}}},
    // 5: J
    {{{0,-1},{0,0},{0,1},{-1,1}}, {{-1,-1},{-1,0},{0,0},{1,0}},
     {{0,-1},{1,-1},{0,0},{0,1}}, {{-1,0},{0,0},{1,0},{1,1}}},
    // 6: L
    {{{0,-1},{0,0},{0,1},{1,1}}, {{-1,0},{0,0},{1,0},{-1,1}},
     {{-1,-1},{0,-1},{0,0},{0,1}}, {{1,-1},{-1,0},{0,0},{1,0}}},
};

// ===== СОСТОЯНИЕ =====
enum TetState { TET_PLAYING, TET_PAUSED, TET_GAMEOVER, TET_DONE };

static uint8_t  field[TET_ROWS][TET_COLS];     // зафиксированные блоки
static uint8_t  prevField[TET_ROWS][TET_COLS]; // предыдущий кадр для dirty
static int8_t   curType, curRot, curCol, curRow;
static int8_t   prevType, prevRot, prevCol, prevRow; // для стирания старой позиции
static int8_t   prevGhostRow;                        // FIX: сохраняем явно
static int8_t   nextType, prevNextType;
static TetState tetState;
static uint32_t score, hiScore, prevScore, prevHiScore;
static uint16_t level, linesCleared, prevLevel, prevLines;
static int16_t  fallTimer, lockTimer;
static bool     lockActive;
static uint32_t lastMoveTime;
static bool     fullRedraw; // принудительная полная перерисовка

// Буфер фона
static uint16_t* bgBuf   = nullptr;
static bool      bgReady = false;

// Счётчики свечения диодов
static int8_t gdiodeGlow = 0;
static int8_t rdiodeGlow = 0;

// ===== ЗАГРУЗКА ФОНА (как в меню) =====
static bool loadBg() {
    if (!sdcard_ready()) return false;
    File f = SD.open("/tetris_bg.raw", FILE_READ);
    if (!f) {
        Serial.println("[TETRIS] /tetris_bg.raw не найден");
        return false;
    }
    
    // Проверяем размер файла
    size_t fileSize = f.size();
    if (fileSize < 4) {
        Serial.println("[TETRIS] Файл слишком маленький");
        f.close();
        return false;
    }
    
    // Читаем заголовок RAW файла (width, height по 2 байта, little-endian)
    uint8_t header[4];
    if (f.read(header, 4) != 4) {
        Serial.println("[TETRIS] Ошибка чтения заголовка");
        f.close();
        return false;
    }
    
    uint16_t w = header[0] | (header[1] << 8);
    uint16_t h = header[2] | (header[3] << 8);
    
    // Проверяем разумность размеров (максимум 320x320)
    if (w == 0 || h == 0 || w > 320 || h > 320) {
        Serial.printf("[TETRIS] Неверный размер: %dx%d\n", w, h);
        f.close();
        return false;
    }
    
    size_t sz = w * h * 2;  // размер пикселей в байтах (RGB565)
    
    // Проверяем что размер файла соответствует ожидаемому
    if (fileSize != sz + 4) {
        Serial.printf("[TETRIS] Размер файла не соответствует: ожидалось %d, получено %d\n", 
                      sz + 4, fileSize);
        f.close();
        return false;
    }

    // Удаляем спрайт — освобождаем 108KB (как в меню)
    fb.deleteSprite();

    bgBuf = (uint16_t*)malloc(sz);
    if (!bgBuf) bgBuf = (uint16_t*)ps_malloc(sz);
    if (!bgBuf) {
        f.close();
        Serial.println("[TETRIS] Нет памяти для фона");
        // Пересоздаём спрайт обратно
        fb.createSprite(SCR_W, SCR_H);
        fb.setSwapBytes(true);
        return false;
    }

    // Читаем пиксели
    size_t bytesRead = f.read((uint8_t*)bgBuf, sz);
    f.close();
    
    if (bytesRead != sz) {
        Serial.printf("[TETRIS] Прочитано %d байт, ожидалось %d\n", bytesRead, sz);
        free(bgBuf);
        bgBuf = nullptr;
        fb.createSprite(SCR_W, SCR_H);
        fb.setSwapBytes(true);
        return false;
    }
    
    bgReady = true;
    Serial.printf("[TETRIS] Фон загружен: %dx%d, %d байт\n", w, h, sz);
    // Спрайт НЕ пересоздаём — рисуем напрямую в tft
    return true;
}

// ===== FIX: корректное копирование прямоугольника из bgBuf =====
// bgBuf — полный экран 170×320, stride = SCR_W.
// pushImage() ожидает плоский блок w×h подряд в памяти.
// Копируем построчно — каждая строка начинается с правильного смещения.
static void pushBgRect(int x, int y, int w, int h) {
    if (bgReady && bgBuf) {
        for (int row = 0; row < h; row++) {
            tft.pushImage(x, y + row, w, 1,
                          bgBuf + (y + row) * SCR_W + x);
        }
    } else {
        tft.fillRect(x, y, w, h, COL_BLACK);
    }
}

// Нарисовать весь фон (полный экран — stride совпадает, тут ОК)
static void drawBg() {
    if (bgReady && bgBuf)
        tft.pushImage(0, 0, SCR_W, SCR_H, bgBuf);
    else
        tft.fillScreen(COL_BLACK);
}

// ===== ВСПОМОГАТЕЛЬНЫЕ =====
static int16_t getFallFrames() {
    return max((int16_t)TET_FALL_FRAMES_MIN,
               (int16_t)(TET_FALL_FRAMES_BASE - (level - 1) * 2));
}
static int8_t randomType() { return (int8_t)(esp_random() % 7); }

static bool canPlace(int8_t type, int8_t rot, int8_t col, int8_t row) {
    for (int i = 0; i < 4; i++) {
        int8_t c = col + TETROMINOS[type][rot][i][0];
        int8_t r = row + TETROMINOS[type][rot][i][1];
        if (c < 0 || c >= TET_COLS || r >= TET_ROWS) return false;
        if (r >= 0 && field[r][c]) return false;
    }
    return true;
}

static void lockPiece() {
    for (int i = 0; i < 4; i++) {
        int8_t c = curCol + TETROMINOS[curType][curRot][i][0];
        int8_t r = curRow + TETROMINOS[curType][curRot][i][1];
        if (r >= 0 && r < TET_ROWS && c >= 0 && c < TET_COLS)
            field[r][c] = curType + 1;
    }
}

static int8_t clearLines() {
    int8_t n = 0;
    for (int r = TET_ROWS - 1; r >= 0; r--) {
        bool full = true;
        for (int c = 0; c < TET_COLS; c++) if (!field[r][c]) { full = false; break; }
        if (full) {
            for (int rr = r; rr > 0; rr--)
                for (int c = 0; c < TET_COLS; c++) field[rr][c] = field[rr-1][c];
            for (int c = 0; c < TET_COLS; c++) field[0][c] = 0;
            n++; r++;
        }
    }
    return n;
}

static void addScore(int8_t lines) {
    static const uint16_t pts[5] = {0, 100, 300, 500, 800};
    if (lines >= 1 && lines <= 4) score += (uint32_t)pts[lines] * level;
    linesCleared += lines;
    uint16_t newLevel = min((uint16_t)15, (uint16_t)(linesCleared / 10 + 1));
    if (newLevel > level) {
        tetris_audio_play(TETRIS_SFX_LEVEL_UP);  // звук повышения уровня
    }
    level = newLevel;
}

// Позиция призрака
static int8_t ghostRow() {
    int8_t gr = curRow;
    while (canPlace(curType, curRot, curCol, gr + 1)) gr++;
    return gr;
}

static void spawnPiece() {
    // Запоминаем предыдущую позицию для стирания
    prevType = curType; prevRot = curRot;
    prevCol  = curCol;  prevRow = curRow;
    prevGhostRow = -1; // нет валидного призрака от предыдущей фигуры

    curType = nextType; nextType = randomType();
    curRot = 0; curCol = TET_COLS / 2; curRow = 1;
    lockActive = false; lockTimer = 0; fallTimer = getFallFrames();

    if (!canPlace(curType, curRot, curCol, curRow)) {
        tetState = TET_GAMEOVER;
        tetris_audio_play(TETRIS_SFX_GAME_OVER);  // звук проигрыша
        if (score > hiScore) { hiScore = score; sdcard_save_hiscore(hiScore); }
    }
    fullRedraw = true; // новая фигура → полная перерисовка
}

// ===== INIT =====
void tetris_init() {
    memset(field,     0, sizeof(field));
    memset(prevField, 0xFF, sizeof(prevField)); // заведомо отличается → всё перерисуется
    score = 0; prevScore = 0xFFFFFFFF;
    level = 1; prevLevel = 0xFF;
    linesCleared = 0; prevLines = 0xFFFF;
    tetState = TET_PLAYING;
    lastMoveTime = 0;
    fullRedraw = true;
    hiScore = sdcard_load_hiscore(); prevHiScore = 0xFFFFFFFF;
    if (!bgReady) loadBg();
    nextType = randomType(); prevNextType = -1;
    curType = -1; curRot = 0; curCol = 0; curRow = 0;
    prevType = -1;
    prevGhostRow = -1;
    spawnPiece();
    
    // Обнуление счётчиков свечения диодов
    gdiodeGlow = 0;
    rdiodeGlow = 0;
    
    // Инициализация звуковой системы игры
    tetris_audio_init();
}

void tetris_release() {
    if (bgBuf) { free(bgBuf); bgBuf = nullptr; bgReady = false; }
    // Пересоздаём спрайт для меню
    fb.createSprite(SCR_W, SCR_H);
    fb.setSwapBytes(true);
    fb.fillSprite(0x0000);
    Serial.println("[TETRIS] Спрайт восстановлен для меню");
}

bool tetris_finished() { return tetState == TET_DONE; }

// ===== UPDATE =====
void tetris_update() {
    // Декремент счётчиков свечения диодов (каждый кадр!)
    if (gdiodeGlow > 0) gdiodeGlow--;
    if (rdiodeGlow > 0) rdiodeGlow--;
    
    if (tetState == TET_GAMEOVER) {
        if (joystick_just_pressed(BTN_SW6) || joystick_just_pressed(BTN_SW2))
            tetState = TET_DONE;
        return;
    }
    if (tetState == TET_DONE) return;

    if (joystick_just_pressed(BTN_SW6)) {
        tetState = (tetState == TET_PLAYING) ? TET_PAUSED : TET_PLAYING;
        fullRedraw = true;
        return;
    }
    if (tetState == TET_PAUSED) {
        if (joystick_just_pressed(BTN_SW5)) tetState = TET_DONE;
        return;
    }

    // Запоминаем позицию ДО изменений — для стирания
    prevType = curType; prevRot = curRot;
    prevCol  = curCol;  prevRow = curRow;
    // FIX: сохраняем позицию призрака ДО изменения curCol/curRow
    prevGhostRow = ghostRow();

    // Движение
    int ax = joystick_axis_x();
    uint32_t now = millis();
    if (ax != 0) {
        if (now - lastMoveTime > 120) {
            if (canPlace(curType, curRot, curCol + ax, curRow)) {
                curCol += ax; lockTimer = 0;
                tetris_audio_play(TETRIS_SFX_MOVE);
            }
            lastMoveTime = now;
        }
    } else { lastMoveTime = 0; }

    // Поворот
    if (joystick_just_pressed(BTN_SW2)) {
        int8_t nr = (curRot + 1) % 4;
        if      (canPlace(curType, nr, curCol,     curRow)) { curRot = nr; tetris_audio_play(TETRIS_SFX_ROTATE); rdiodeGlow = TET_DIODE_GLOW_FRAMES; }
        else if (canPlace(curType, nr, curCol - 1, curRow)) { curRot = nr; curCol--; tetris_audio_play(TETRIS_SFX_ROTATE); rdiodeGlow = TET_DIODE_GLOW_FRAMES; }
        else if (canPlace(curType, nr, curCol + 1, curRow)) { curRot = nr; curCol++; tetris_audio_play(TETRIS_SFX_ROTATE); rdiodeGlow = TET_DIODE_GLOW_FRAMES; }
        lockTimer = 0;
    }

    // Падение
    bool softDrop = (joystick_axis_y() > 0);
    if (--fallTimer <= 0) {
        fallTimer = softDrop ? TET_SOFT_DROP_FRAMES : getFallFrames();
        if (canPlace(curType, curRot, curCol, curRow + 1)) {
            curRow++; if (softDrop) score++;
            lockActive = false; lockTimer = 0;
        } else { lockActive = true; }
    }

    // Фиксация
    if (lockActive && ++lockTimer >= TET_LOCK_DELAY_FRAMES) {
        lockPiece();
        tetris_audio_play(TETRIS_SFX_DROP);  // звук падения фигуры
        
        int8_t clearedLines = clearLines();
        if (clearedLines > 0) {
            gdiodeGlow = TET_DIODE_GLOW_FRAMES;  // включаем зелёный диод
            // Звук зависит от количества линий
            if (clearedLines == 4) {
                tetris_audio_play(TETRIS_SFX_TETRIS);  // 4 линии — Тетрис!
            } else {
                tetris_audio_play(TETRIS_SFX_LINE_CLEAR);  // 1-3 линии
            }
        }
        
        addScore(clearedLines);
        spawnPiece(); // внутри устанавливает fullRedraw = true
    }
    
    // Генерация звуковых семплов для I2S (вызывать каждый кадр)
    tetris_audio_update();
}

// ===== DRAW (напрямую в tft) =====

// Нарисовать один блок в tft
static void tftBlock(int col, int row, uint16_t color) {
    int px = TET_FIELD_X + col * TET_CELL;
    int py = TET_FIELD_Y + row * TET_CELL;
    if (row < 0 || row >= TET_ROWS) return;

    if (color == 0x0000) {
        // Пустая клетка — восстанавливаем фрагмент фона
        // FIX: pushBgRect копирует построчно, учитывая stride SCR_W
        pushBgRect(px, py, TET_CELL, TET_CELL);
        return;
    }

    // Цветной блок с бликом
    tft.fillRect(px + 1, py + 1, TET_CELL - 2, TET_CELL - 2, color);
    tft.drawFastHLine(px, py, TET_CELL, 0xFFFF);
    tft.drawFastVLine(px, py, TET_CELL, 0xFFFF);
    tft.drawFastHLine(px, py + TET_CELL - 1, TET_CELL, 0x4208);
    tft.drawFastVLine(px + TET_CELL - 1, py, TET_CELL, 0x4208);
}

// Нарисовать фигуру
static void drawPiece(int8_t type, int8_t rot, int8_t col, int8_t row, bool ghost) {
    if (type < 0) return;
    for (int i = 0; i < 4; i++) {
        int8_t c = col + TETROMINOS[type][rot][i][0];
        int8_t r = row + TETROMINOS[type][rot][i][1];
        if (r >= 0 && r < TET_ROWS && c >= 0 && c < TET_COLS) {
            if (ghost)
                tft.drawRect(TET_FIELD_X + c*TET_CELL, TET_FIELD_Y + r*TET_CELL,
                             TET_CELL, TET_CELL, 0x2104);
            else
                tftBlock(c, r, BLOCK_COLOR[type + 1]);
        }
    }
}

// Значения в экранчиках — напрямую в tft
static void drawPanelValue(int x, int y, int w, int h, uint32_t val, uint16_t color) {
    // FIX: pushBgRect вместо сломанного pushImage
    pushBgRect(x, y, w, h);
    // Рисуем значение
    tft.setTextColor(color);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.drawNumber(val, x + w/2, y + h/2);
    tft.setTextDatum(TL_DATUM);
}

static void drawNextPreview() {
    // FIX: pushBgRect вместо сломанного pushImage
    pushBgRect(TET_NEXT_X, TET_NEXT_Y, TET_NEXT_W, TET_NEXT_H);

    uint16_t c16 = BLOCK_COLOR[nextType + 1];
    int8_t ms = 5;
    for (int i = 0; i < 4; i++) {
        int8_t dc = TETROMINOS[nextType][0][i][0];
        int8_t dr = TETROMINOS[nextType][0][i][1];
        int px = TET_NEXT_X + 2 + (dc + 1) * ms;
        int py = TET_NEXT_Y + 2 + (dr + 1) * ms;
        tft.fillRect(px, py, ms - 1, ms - 1, c16);
    }
}

void tetris_draw() {
    if (tetState == TET_DONE) return;

    // ── Полная перерисовка (старт, новая фигура, после clearLines) ──
    if (fullRedraw) {
        drawBg(); // весь экран из bgBuf — stride = SCR_W = w, тут ОК

        // Всё поле
        for (int r = 0; r < TET_ROWS; r++)
            for (int c = 0; c < TET_COLS; c++)
                if (field[r][c])
                    tftBlock(c, r, BLOCK_COLOR[field[r][c]]);

        // Призрак и текущая фигура
        int8_t gr = ghostRow();
        if (gr != curRow) drawPiece(curType, curRot, curCol, gr, true);
        drawPiece(curType, curRot, curCol, curRow, false);

        // Все панели
        drawNextPreview();
        drawPanelValue(TET_LVL_X,   TET_LVL_Y,   TET_LVL_W,   TET_LVL_H,   level,        COL_CYAN);
        drawPanelValue(TET_LINES_X, TET_LINES_Y, TET_LINES_W, TET_LINES_H, linesCleared, COL_GREEN);
        drawPanelValue(TET_HI_X,    TET_HI_Y,    TET_HI_W,    TET_HI_H,    hiScore,      COL_GOLD);
        drawPanelValue(TET_SC_X,    TET_SC_Y,    TET_SC_W,    TET_SC_H,    score,         COL_YELLOW);

        memcpy(prevField, field, sizeof(field));
        prevScore = score; prevHiScore = hiScore;
        prevLevel = level; prevLines = linesCleared;
        prevNextType = nextType;
        fullRedraw = false;
        return;
    }

    // ── Частичная перерисовка — только изменения ──

    // 1. Стираем старый призрак (восстанавливаем фон / зафиксированный блок)
    //    FIX: используем сохранённый prevGhostRow вместо пересчёта
    if (prevType >= 0 && prevGhostRow >= 0 && prevGhostRow != prevRow) {
        for (int i = 0; i < 4; i++) {
            int8_t c = prevCol + TETROMINOS[prevType][prevRot][i][0];
            int8_t r = prevGhostRow + TETROMINOS[prevType][prevRot][i][1];
            if (r >= 0 && r < TET_ROWS && c >= 0 && c < TET_COLS)
                tftBlock(c, r, BLOCK_COLOR[field[r][c]]);
        }
    }

    // 2. Стираем старую фигуру
    if (prevType >= 0) {
        for (int i = 0; i < 4; i++) {
            int8_t c = prevCol + TETROMINOS[prevType][prevRot][i][0];
            int8_t r = prevRow + TETROMINOS[prevType][prevRot][i][1];
            if (r >= 0 && r < TET_ROWS && c >= 0 && c < TET_COLS)
                tftBlock(c, r, BLOCK_COLOR[field[r][c]]);
        }
    }

    // 3. Перерисовываем изменившиеся клетки поля
    for (int r = 0; r < TET_ROWS; r++)
        for (int c = 0; c < TET_COLS; c++)
            if (field[r][c] != prevField[r][c])
                tftBlock(c, r, BLOCK_COLOR[field[r][c]]);
    memcpy(prevField, field, sizeof(field));

    // 4. Новый призрак и фигура
    int8_t gr = ghostRow();
    if (gr != curRow) drawPiece(curType, curRot, curCol, gr, true);
    drawPiece(curType, curRot, curCol, curRow, false);

    // 5. Панели — только если изменились
    if (nextType != prevNextType) { drawNextPreview(); prevNextType = nextType; }
    if (level != prevLevel) {
        drawPanelValue(TET_LVL_X, TET_LVL_Y, TET_LVL_W, TET_LVL_H, level, COL_CYAN);
        prevLevel = level;
    }
    if (linesCleared != prevLines) {
        drawPanelValue(TET_LINES_X, TET_LINES_Y, TET_LINES_W, TET_LINES_H, linesCleared, COL_GREEN);
        prevLines = linesCleared;
    }
    if (score != prevScore) {
        drawPanelValue(TET_SC_X, TET_SC_Y, TET_SC_W, TET_SC_H, score, COL_YELLOW);
        prevScore = score;
    }
    if (hiScore != prevHiScore) {
        drawPanelValue(TET_HI_X, TET_HI_Y, TET_HI_W, TET_HI_H, hiScore, COL_GOLD);
        prevHiScore = hiScore;
    }

    // 6. Пауза / Game Over — поверх всего
    if (tetState == TET_PAUSED) {
        int cx = TET_FIELD_X + (TET_COLS * TET_CELL) / 2;
        int cy = TET_FIELD_Y + (TET_ROWS * TET_CELL) / 2;
        tft.fillRect(TET_FIELD_X, cy - 18, TET_COLS * TET_CELL, 36, 0x0841);
        tft.setTextDatum(MC_DATUM);
        tft.setTextSize(2); tft.setTextColor(COL_YELLOW);
        tft.drawString("PAUSE", cx, cy - 6);
        tft.setTextSize(1); tft.setTextColor(COL_LTGRAY);
        tft.drawString("SW6-resume  SW5-menu", cx, cy + 10);
        tft.setTextDatum(TL_DATUM);
    }

    if (tetState == TET_GAMEOVER) {
        int cx = TET_FIELD_X + (TET_COLS * TET_CELL) / 2;
        int cy = TET_FIELD_Y + (TET_ROWS * TET_CELL) / 2;
        tft.fillRect(TET_FIELD_X, cy - 24, TET_COLS * TET_CELL, 48, 0x0841);
        tft.setTextDatum(MC_DATUM);
        tft.setTextSize(1); tft.setTextColor(COL_RED);
        tft.drawString("GAME OVER", cx, cy - 14);
        if (score >= hiScore && score > 0) {
            tft.setTextColor(COL_GOLD);
            tft.drawString("NEW RECORD!", cx, cy - 2);
        }
        tft.setTextColor(COL_LTGRAY);
        tft.drawString("SW6 - menu", cx, cy + 14);
        tft.setTextDatum(TL_DATUM);
    }
    
    // Отрисовка свечения диодов
    if (gdiodeGlow > 0) {
        tft.fillCircle(TET_GDIODE_X, TET_GDIODE_Y, TET_GDIODE_R, TET_COLOR_S);
        if (gdiodeGlow > TET_DIODE_GLOW_FRAMES / 2) {
            tft.drawCircle(TET_GDIODE_X, TET_GDIODE_Y, TET_GDIODE_R + 1, TET_COLOR_S);
        }
    }
    if (rdiodeGlow > 0) {
        tft.fillCircle(TET_RDIODE_X, TET_RDIODE_Y, TET_RDIODE_R, TET_COLOR_Z);
        if (rdiodeGlow > TET_DIODE_GLOW_FRAMES / 2) {
            tft.drawCircle(TET_RDIODE_X, TET_RDIODE_Y, TET_RDIODE_R + 1, TET_COLOR_Z);
        }
    }
}