#include <Arduino.h>
#include <driver/i2s.h>
#include "audio.h"
#include "config.h"

// ============================================================
//  audio.cpp — синтез звука через I2S + MAX98357
//
//  Каждый SFX описывается набором сегментов:
//  { частота Гц, длительность мс, форма волны, громкость 0-255 }
//  Сегменты воспроизводятся последовательно — так получаем
//  составные звуки (выстрел: тон + спад, взрыв: шум + тон).
//
//  Синтез: на каждый вызов audio_update() генерируем
//  AUDIO_CHUNK_SAMPLES сэмплов и отправляем в I2S DMA.
//  16-бит моно, дублируем в оба канала для MAX98357.
// ============================================================

#define I2S_PORT         I2S_NUM_0
#define AUDIO_CHUNK_SAMPLES  256   // сэмплов за одно обновление (~11мс при 22050Гц)
#define MAX_SEGMENTS          6    // максимум сегментов в одном эффекте
// Динамическая громкость (изменяется из меню паузы)
static int masterVolume = 180;

void audio_set_volume(int v) {
    masterVolume = constrain(v, 0, 255);
}

// Формы волны
enum WaveForm {
    WAVE_SQUARE,   // меандр — резкий, ретро-аркадный
    WAVE_SINE,     // синус — мягкий
    WAVE_NOISE,    // псевдошум — взрывы, попадания
    WAVE_SWEEP_DN, // частота падает — выстрел
    WAVE_SWEEP_UP  // частота растёт — power-up
};

struct SfxSegment {
    uint16_t freqHz;      // базовая частота (0 = пауза)
    uint16_t durationMs;
    WaveForm wave;
    uint8_t  volume;      // 0-255
};

struct SfxDef {
    uint8_t    segCount;
    SfxSegment segs[MAX_SEGMENTS];
};

// ============================================================
//  БИБЛИОТЕКА ЭФФЕКТОВ
// ============================================================
static const SfxDef SFX_TABLE[] = {

    // SFX_SHOOT — короткий пиксельный выстрел
    { 2, {
        { 880, 25, WAVE_SQUARE,   200 },
        { 440, 20, WAVE_SWEEP_DN, 140 },
    }},

    // SFX_CHARGE_FIRE — мощный заряженный выстрел
    { 3, {
        { 220, 30,  WAVE_NOISE,   160 },
        { 660, 60,  WAVE_SWEEP_UP,220 },
        { 330, 40,  WAVE_SWEEP_DN,180 },
    }},

    // SFX_ENEMY_HIT — попадание во врага
    { 2, {
        { 600, 20, WAVE_SQUARE,   180 },
        { 300, 25, WAVE_SWEEP_DN, 120 },
    }},

    // SFX_PLAYER_HIT — удар по игроку
    { 3, {
        { 150, 40,  WAVE_NOISE,  220 },
        { 100, 60,  WAVE_SQUARE, 200 },
        {   0, 20,  WAVE_SQUARE,   0 },
    }},

    // SFX_EXPLOSION — большой взрыв
    { 4, {
        { 80,  50,  WAVE_NOISE,   255 },
        { 120, 80,  WAVE_NOISE,   200 },
        { 60,  70,  WAVE_SWEEP_DN,160 },
        { 40,  60,  WAVE_NOISE,   100 },
    }},

    // SFX_STAGE_CLEAR — победная трель
    { 4, {
        { 523, 80,  WAVE_SINE, 180 },
        { 659, 80,  WAVE_SINE, 180 },
        { 784, 80,  WAVE_SINE, 200 },
        { 1047,120, WAVE_SINE, 220 },
    }},

    // SFX_EXTRA_LIFE — щит активирован (восходящий звон)
    { 3, {
        { 440, 60,  WAVE_SINE, 160 },
        { 660, 60,  WAVE_SINE, 180 },
        { 880, 80,  WAVE_SINE, 200 },
    }},

    // SFX_BOMB — лазер (длинный нарастающий тон)
    { 3, {
        { 200, 40,  WAVE_SWEEP_UP, 180 },
        { 800, 80,  WAVE_SQUARE,   200 },
        { 400, 50,  WAVE_SWEEP_DN, 140 },
    }},

    // SFX_SHIELD_END — щит истекает (предупреждение)
    { 2, {
        { 330, 60, WAVE_SINE, 140 },
        { 220, 60, WAVE_SINE, 100 },
    }},
};

// ============================================================
//  СОСТОЯНИЕ ВОСПРОИЗВЕДЕНИЯ
// ============================================================
static bool     audioReady    = false;
static int8_t   currSeg       = -1;      // текущий сегмент (-1 = тишина)
static uint8_t  currSfxIdx    = 0;
static uint32_t segSamplesLeft = 0;      // сэмплов осталось в сегменте
static float    phase          = 0.0f;   // фаза генератора (0..1)
static float    sweepFreq      = 0.0f;   // текущая частота при sweep

// Приоритет эффектов — больше = важнее
static const uint8_t SFX_PRIORITY[] = {
    1,  // SHOOT
    2,  // CHARGE_FIRE
    1,  // ENEMY_HIT
    4,  // PLAYER_HIT
    5,  // EXPLOSION
    3,  // STAGE_CLEAR
    3,  // EXTRA_LIFE
    2,  // BOMB
    2,  // SHIELD_END
};
static uint8_t currPriority = 0;

// ============================================================
//  INIT
// ============================================================
void audio_init() {
    i2s_config_t cfg = {
        .mode                 = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate          = I2S_SAMPLE_RATE,
        .bits_per_sample      = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags     = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count        = 4,
        .dma_buf_len          = AUDIO_CHUNK_SAMPLES,
        .use_apll             = false,
        .tx_desc_auto_clear   = true,
    };
    i2s_pin_config_t pins = {
        .bck_io_num   = I2S_BCLK,
        .ws_io_num    = I2S_LRCLK,
        .data_out_num = I2S_DIN,
        .data_in_num  = I2S_PIN_NO_CHANGE,
    };
    esp_err_t err = i2s_driver_install(I2S_PORT, &cfg, 0, NULL);
    if (err != ESP_OK) {
        Serial.printf("[AUDIO] i2s_driver_install error: %d\n", err);
        return;
    }
    i2s_set_pin(I2S_PORT, &pins);
    i2s_zero_dma_buffer(I2S_PORT);
    audioReady = true;
    Serial.println("[AUDIO] I2S OK (MAX98357)");
}

// ============================================================
//  PLAY
// ============================================================
void audio_play(SoundEffect sfx) {
    if (!audioReady) return;
    uint8_t idx = (uint8_t)sfx;
    if (idx >= sizeof(SFX_TABLE) / sizeof(SfxDef)) return;

    // Прерываем текущий только если новый важнее или тихо
    if (currSeg >= 0 && SFX_PRIORITY[idx] < currPriority) return;

    currSfxIdx    = idx;
    currSeg       = 0;
    currPriority  = SFX_PRIORITY[idx];
    phase         = 0.0f;

    const SfxSegment& seg = SFX_TABLE[idx].segs[0];
    segSamplesLeft = (uint32_t)seg.durationMs * I2S_SAMPLE_RATE / 1000;
    sweepFreq      = (float)seg.freqHz;
}

// ============================================================
//  СИНТЕЗ ОДНОГО СЭМПЛА
// ============================================================
static int16_t synthSample(const SfxSegment& seg) {
    if (seg.freqHz == 0) return 0;

    float freq = seg.freqHz;
    int16_t raw = 0;

    // Для sweep пересчитываем текущую частоту
    if (seg.wave == WAVE_SWEEP_DN || seg.wave == WAVE_SWEEP_UP) {
        freq = sweepFreq;
    }

    float phaseInc = freq / (float)I2S_SAMPLE_RATE;

    switch (seg.wave) {
        case WAVE_SQUARE:
            raw = (phase < 0.5f) ? 8000 : -8000;
            break;
        case WAVE_SINE:
            raw = (int16_t)(sinf(phase * 2.0f * 3.14159f) * 8000.0f);
            break;
        case WAVE_NOISE:
            raw = (int16_t)((random(65536) - 32768) >> 2);
            break;
        case WAVE_SWEEP_DN:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 0.9998f;  // частота падает
            if (sweepFreq < 40.0f) sweepFreq = 40.0f;
            phaseInc = sweepFreq / (float)I2S_SAMPLE_RATE;
            break;
        case WAVE_SWEEP_UP:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 1.0002f;  // частота растёт
            if (sweepFreq > 4000.0f) sweepFreq = 4000.0f;
            phaseInc = sweepFreq / (float)I2S_SAMPLE_RATE;
            break;
    }

    phase += phaseInc;
    if (phase >= 1.0f) phase -= 1.0f;

    // Применяем громкость сегмента и мастер-громкость
    return (int16_t)((int32_t)raw * seg.volume / 255 * masterVolume / 255);
}

// ============================================================
//  UPDATE — вызывать каждый кадр из game loop
// ============================================================
void audio_update() {
    if (!audioReady || currSeg < 0) return;

    const SfxDef& sfx    = SFX_TABLE[currSfxIdx];
    static int16_t buf[AUDIO_CHUNK_SAMPLES * 2]; // стерео (L+R)
    int written = 0;
    int i = 0;

    while (i < AUDIO_CHUNK_SAMPLES) {
        if (segSamplesLeft == 0) {
            // Переходим к следующему сегменту
            currSeg++;
            if (currSeg >= sfx.segCount) {
                // Эффект закончен — заполняем остаток тишиной
                while (i < AUDIO_CHUNK_SAMPLES) {
                    buf[i*2]   = 0;
                    buf[i*2+1] = 0;
                    i++;
                }
                currSeg      = -1;
                currPriority = 0;
                break;
            }
            phase         = 0.0f;
            const SfxSegment& ns = sfx.segs[currSeg];
            segSamplesLeft = (uint32_t)ns.durationMs * I2S_SAMPLE_RATE / 1000;
            sweepFreq      = (float)ns.freqHz;
        }

        const SfxSegment& seg = sfx.segs[currSeg];
        int16_t s = synthSample(seg);
        buf[i*2]   = s;  // Left
        buf[i*2+1] = s;  // Right (MAX98357 ожидает оба канала)
        segSamplesLeft--;
        i++;
    }

    // Отправляем в I2S (неблокирующий режим через DMA)
    size_t bytesWritten = 0;
    i2s_write(I2S_PORT, buf, sizeof(buf), &bytesWritten, 0);
}