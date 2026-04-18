#include <Arduino.h>
#include <SPI.h>
#include <SD.h>      // встроенная библиотека ESP32 framework (не arduino-libraries/SD)
#include "sdcard.h"
#include "config.h"

static bool _ready = false;
static SPIClass sdSPI(HSPI);  // отдельная SPI шина для SD

bool sdcard_init() {
    Serial.println("[SD] Инициализация...");

    // Поднимаем CS до старта чтобы избежать паразитных сигналов
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    delay(300);

    sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

    // 5 попыток с нарастающей паузой
    for (int attempt = 1; attempt <= 5; attempt++) {
        if (SD.begin(SD_CS, sdSPI, 18000000)) {
            _ready = true;
            uint64_t sizeMB = SD.cardSize() / (1024 * 1024);
            Serial.printf("[SD] OK. Размер: %llu МБ\n", sizeMB);
            return true;
        }
        Serial.printf("[SD] Попытка %d/5 не удалась\n", attempt);
        SD.end();
        digitalWrite(SD_CS, HIGH);
        delay(attempt * 200);
    }

    _ready = false;
    Serial.println("[SD] Карта не найдена. Рекорд не будет сохраняться.");
    return false;
}

bool sdcard_ready() {
    return _ready;
}

uint32_t sdcard_load_hiscore() {
    if (!_ready) return 0;

    File f = SD.open(HISCORE_PATH, FILE_READ);
    if (!f) return 0;

    String line = f.readStringUntil('\n');
    f.close();

    uint32_t score = (uint32_t)line.toInt();
    Serial.printf("[SD] Рекорд загружен: %lu\n", score);
    return score;
}

void sdcard_save_hiscore(uint32_t score) {
    if (!_ready) return;

    File f = SD.open(HISCORE_PATH, FILE_WRITE);
    if (!f) {
        Serial.println("[SD] Ошибка записи рекорда");
        return;
    }
    f.println(score);
    f.close();
    Serial.printf("[SD] Рекорд сохранён: %lu\n", score);
}
