#include "audio.h"

#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/i2s.h"
#include "esp_log.h"

static const char *TAG = "AUDIO";

/* MAX98357 I2S 引脚（按你当前接线：DIN,BCLK,LRC -> 40,41,42） */
#define AUDIO_I2S_BCK_IO   (41)
#define AUDIO_I2S_WS_IO    (42)
#define AUDIO_I2S_DO_IO    (40)

/* I2S 参数：简单提示音足够，16k/16bit/双声道（L/R 同步） */
#define AUDIO_SAMPLE_RATE_HZ (16000)
#define AUDIO_BITS_PER_SAMPLE (I2S_BITS_PER_SAMPLE_16BIT)
#define AUDIO_CHANNEL_FMT (I2S_CHANNEL_FMT_RIGHT_LEFT)

/* “click” 音参数：短促方波，避免太刺耳 */
#define CLICK_FREQ_HZ     (1800)
#define CLICK_DURATION_MS (25)
#define CLICK_AMPLITUDE   (1800) /* 16bit PCM 振幅，越大越响 */

typedef enum {
    AUDIO_EVT_CLICK = 1,
} audio_evt_t;

static QueueHandle_t s_audio_q = NULL;
static bool s_inited = false;

static void audio_write_silence_ms(uint32_t ms)
{
    const int samples = (int)((AUDIO_SAMPLE_RATE_HZ * (uint64_t)ms) / 1000ULL);
    int16_t frame[2] = {0, 0};
    size_t written = 0;
    for (int i = 0; i < samples; i++) {
        (void)i2s_write(I2S_NUM_0, frame, sizeof(frame), &written, portMAX_DELAY);
    }
}

static void audio_play_square(int freq_hz, uint32_t duration_ms, int16_t amp)
{
    if (freq_hz <= 0) return;
    if (amp < 0) amp = -amp;
    if (amp > 12000) amp = 12000; /* 防止过载失真 */

    const int total_samples = (int)((AUDIO_SAMPLE_RATE_HZ * (uint64_t)duration_ms) / 1000ULL);
    const int half_period_samples = (AUDIO_SAMPLE_RATE_HZ / (freq_hz * 2));
    if (half_period_samples <= 0) return;

    int16_t frame[2];
    int level = 1;
    int countdown = half_period_samples;
    size_t written = 0;

    for (int i = 0; i < total_samples; i++) {
        if (--countdown <= 0) {
            level = -level;
            countdown = half_period_samples;
        }
        int16_t v = (int16_t)(level > 0 ? amp : -amp);
        frame[0] = v; /* L */
        frame[1] = v; /* R */
        (void)i2s_write(I2S_NUM_0, frame, sizeof(frame), &written, portMAX_DELAY);
    }
}

static void audio_task(void *arg)
{
    (void)arg;

    /* 上电后先输出少量静音，让功放稳定 */
    audio_write_silence_ms(20);

    while (1) {
        audio_evt_t evt;
        if (xQueueReceive(s_audio_q, &evt, portMAX_DELAY) == pdTRUE) {
            switch (evt) {
                case AUDIO_EVT_CLICK:
                    audio_play_square(CLICK_FREQ_HZ, CLICK_DURATION_MS, CLICK_AMPLITUDE);
                    audio_write_silence_ms(10);
                    break;
                default:
                    break;
            }
        }
    }
}

bool audio_init(void)
{
    if (s_inited) return true;

    s_audio_q = xQueueCreate(8, sizeof(audio_evt_t));
    if (!s_audio_q) {
        ESP_LOGE(TAG, "queue create failed");
        return false;
    }

    i2s_config_t i2s_config = {
        .mode = I2S_MODE_MASTER | I2S_MODE_TX,
        .sample_rate = AUDIO_SAMPLE_RATE_HZ,
        .bits_per_sample = AUDIO_BITS_PER_SAMPLE,
        .channel_format = AUDIO_CHANNEL_FMT,
        .communication_format = I2S_COMM_FORMAT_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 6,
        .dma_buf_len = 256,
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0,
    };

    i2s_pin_config_t pin_config = {
        .bck_io_num = AUDIO_I2S_BCK_IO,
        .ws_io_num = AUDIO_I2S_WS_IO,
        .data_out_num = AUDIO_I2S_DO_IO,
        .data_in_num = I2S_PIN_NO_CHANGE,
    };

    esp_err_t err = i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_driver_install failed: %d", (int)err);
        return false;
    }
    err = i2s_set_pin(I2S_NUM_0, &pin_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_set_pin failed: %d", (int)err);
        return false;
    }

    (void)i2s_zero_dma_buffer(I2S_NUM_0);

    if (xTaskCreate(audio_task, "audio", 3072, NULL, 6, NULL) != pdPASS) {
        ESP_LOGE(TAG, "audio task create failed");
        return false;
    }

    s_inited = true;
    ESP_LOGI(TAG, "audio init ok (I2S DIN=%d BCLK=%d LRC=%d)", AUDIO_I2S_DO_IO, AUDIO_I2S_BCK_IO, AUDIO_I2S_WS_IO);
    return true;
}

void audio_play_click(void)
{
    if (!s_inited || !s_audio_q) return;
    audio_evt_t evt = AUDIO_EVT_CLICK;
    (void)xQueueSend(s_audio_q, &evt, 0);
}

