#include "audio.h"
#include <driver/i2s.h>

// ============================================================
//  audio.cpp — общая аудио система
//  I2S + MAX98357 + микшер (SFX + музыка)
// ============================================================

// Конфигурация I2S
#define I2S_NUM         I2S_NUM_0
#define I2S_BCK_PIN     26  // BCLK
#define I2S_WS_PIN      25  // LRC
#define I2S_DATA_PIN    22  // DIN
#define SAMPLE_RATE     22050

// ═══════════════════════════════════════════════════════════
//  ПЕРЕМЕННЫЕ
// ═══════════════════════════════════════════════════════════

// Каналы звуковых эффектов
static SoundChannel channels[MAX_CHANNELS];

// Фоновая музыка
static File musicFile;
static bool musicPlaying = false;
static bool musicLoop = false;
static float musicVolume = 0.25;  // 25% громкость
static int16_t musicBuffer[256];
static int musicBufferPos = 0;
static int musicBufferSize = 0;

// Общая громкость (для меню)
static int masterVolume = 200;

// ═══════════════════════════════════════════════════════════
//  ИНИЦИАЛИЗАЦИЯ I2S
// ═══════════════════════════════════════════════════════════

void audio_init() {
    // Конфигурация I2S
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 64,
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0
    };
    
    // Конфигурация пинов
    i2s_pin_config_t pin_config = {
        .bck_io_num = I2S_BCK_PIN,
        .ws_io_num = I2S_WS_PIN,
        .data_out_num = I2S_DATA_PIN,
        .data_in_num = I2S_PIN_NO_CHANGE
    };
    
    // Инициализация
    i2s_driver_install(I2S_NUM, &i2s_config, 0, NULL);
    i2s_set_pin(I2S_NUM, &pin_config);
    i2s_zero_dma_buffer(I2S_NUM);
    
    // Очистка каналов
    memset(channels, 0, sizeof(channels));
    
    Serial.println("[AUDIO] I2S инициализирован");
}

// ═══════════════════════════════════════════════════════════
//  УПРАВЛЕНИЕ ГРОМКОСТЬЮ (для меню)
// ═══════════════════════════════════════════════════════════

void audio_set_master_volume(int v) {
    masterVolume = constrain(v, 0, 255);
}

int audio_get_master_volume() {
    return masterVolume;
}

// ═══════════════════════════════════════════════════════════
//  ПРЯМАЯ ЗАПИСЬ В I2S (для игр с синтезом)
// ═══════════════════════════════════════════════════════════

void audio_write_samples(int16_t* buf, size_t len) {
    // buf — массив стерео семплов (левый, правый, левый, правый...)
    // len — количество семплов (не байт!)
    size_t bytes_written;
    i2s_write(I2S_NUM, buf, len * sizeof(int16_t), &bytes_written, portMAX_DELAY);
}

// ═══════════════════════════════════════════════════════════
//  УПРАВЛЕНИЕ SFX КАНАЛАМИ
// ═══════════════════════════════════════════════════════════

void channels_assign(uint8_t ch, const int16_t* data, uint32_t len, float vol) {
    if (ch >= MAX_CHANNELS) return;
    channels[ch].data = data;
    channels[ch].length = len;
    channels[ch].volume = vol;
    channels[ch].position = 0;
    channels[ch].active = false;
}

void channels_play(uint8_t ch) {
    if (ch >= MAX_CHANNELS) return;
    channels[ch].position = 0;
    channels[ch].active = true;
}

void channels_stop(uint8_t ch) {
    if (ch >= MAX_CHANNELS) return;
    channels[ch].active = false;
}

void channels_stop_all() {
    for (int i = 0; i < MAX_CHANNELS; i++) {
        channels[i].active = false;
    }
}

// ═══════════════════════════════════════════════════════════
//  УПРАВЛЕНИЕ ФОНОВОЙ МУЗЫКОЙ
// ═══════════════════════════════════════════════════════════

void audio_play_music(const char* filename, bool loop) {
    // Останавливаем старую музыку
    audio_stop_music();
    
    // Проверяем SD карту
    if (!SD.begin()) {
        Serial.println("[AUDIO] SD карта не готова");
        return;
    }
    
    // Проверяем файл
    if (!SD.exists(filename)) {
        Serial.printf("[AUDIO] Музыка не найдена: %s\n", filename);
        return;
    }
    
    // Открываем файл
    musicFile = SD.open(filename, FILE_READ);
    if (!musicFile) {
        Serial.printf("[AUDIO] Ошибка открытия: %s\n", filename);
        return;
    }
    
    // Проверяем размер (минимум 44 байта для WAV заголовка)
    if (musicFile.size() < 44) {
        Serial.println("[AUDIO] Файл слишком маленький");
        musicFile.close();
        return;
    }
    
    // Пропускаем WAV заголовок (44 байта)
    musicFile.seek(44);
    
    // Инициализируем переменные
    musicPlaying = true;
    musicLoop = loop;
    musicBufferPos = 0;
    musicBufferSize = 0;
    
    Serial.printf("[AUDIO] Музыка запущена: %s (loop=%d)\n", filename, loop);
}

void audio_stop_music() {
    if (musicFile) {
        musicFile.close();
    }
    musicPlaying = false;
    musicBufferPos = 0;
    musicBufferSize = 0;
}

void audio_set_music_volume(float volume) {
    musicVolume = constrain(volume, 0.0, 1.0);
}

bool audio_is_music_playing() {
    return musicPlaying;
}

// ═══════════════════════════════════════════════════════════
//  ГЕНЕРАЦИЯ АУДИО (вызывается каждый кадр)
// ═══════════════════════════════════════════════════════════

void audio_update() {
    // ═══ ГЕНЕРАЦИЯ SFX ═══
    int32_t sfx_sample = 0;
    
    for (int ch = 0; ch < MAX_CHANNELS; ch++) {
        if (!channels[ch].active) continue;
        
        SoundChannel* c = &channels[ch];
        
        // Читаем семпл из PROGMEM
        if (c->position < c->length) {
            int16_t sample = pgm_read_word(&c->data[c->position]);
            sample = (int16_t)(sample * c->volume);
            sfx_sample += sample;
            c->position++;
        } else {
            c->active = false;  // звук закончился
        }
    }
    
    // ═══ ЧТЕНИЕ МУЗЫКИ ═══
    int32_t music_sample = 0;
    
    if (musicPlaying && musicFile) {
        // Если буфер пуст, читаем новый блок с SD
        if (musicBufferPos >= musicBufferSize) {
            musicBufferSize = musicFile.read(
                (uint8_t*)musicBuffer, 
                sizeof(musicBuffer)
            ) / 2;  // делим на 2 потому что int16_t = 2 байта
            
            musicBufferPos = 0;
            
            // Если файл закончился
            if (musicBufferSize == 0) {
                if (musicLoop) {
                    // Начинаем заново (пропускаем заголовок)
                    musicFile.seek(44);
                    musicBufferSize = musicFile.read(
                        (uint8_t*)musicBuffer, 
                        sizeof(musicBuffer)
                    ) / 2;
                    musicBufferPos = 0;
                } else {
                    // Останавливаем
                    audio_stop_music();
                }
            }
        }
        
        // Читаем семпл из буфера
        if (musicBufferPos < musicBufferSize) {
            int16_t raw_sample = musicBuffer[musicBufferPos++];
            music_sample = (int32_t)(raw_sample * musicVolume);
        }
    }
    
    // ═══ МИКШЕР: СКЛАДЫВАЕМ SFX + МУЗЫКУ ═══
    int32_t mixed = sfx_sample + music_sample;
    
    // Применяем общую громкость
    mixed = (mixed * masterVolume) / 255;
    
    // Защита от клиппинга (переполнения)
    if (mixed > 32767) {
        mixed = 32767;
    } else if (mixed < -32768) {
        mixed = -32768;
    }
    
    // ═══ ОТПРАВКА В I2S ═══
    int16_t output = (int16_t)mixed;
    
    // Стерео (оба канала одинаковые)
    int16_t stereo[2] = {output, output};
    size_t bytes_written;
    i2s_write(I2S_NUM, stereo, sizeof(stereo), &bytes_written, portMAX_DELAY);
}
