/**
 * @file ai_answer_store.c
 * @brief AI 回答存储：与 msg_store 同结构，供云端/网页下发的 AI 回答显示用
 */

#include "ai_answer_store.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include <time.h>

static const char *TAG = "ai_answer_store";

static ai_answer_item_t s_buffer[AI_ANSWER_STORE_CAPACITY];
static int s_head;
static int s_count;
static SemaphoreHandle_t s_mutex;
static bool s_inited;
static volatile bool s_refresh_needed;
static ai_answer_item_t s_get_copy;

void ai_answer_store_init(void)
{
    if (s_inited) return;
    memset(s_buffer, 0, sizeof(s_buffer));
    s_head = 0;
    s_count = 0;
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        ESP_LOGE(TAG, "create mutex failed");
        return;
    }
    s_refresh_needed = false;
    s_inited = true;
    ESP_LOGI(TAG, "ai_answer_store init ok, cap=%d", AI_ANSWER_STORE_CAPACITY);
}

bool ai_answer_store_add(const char *text)
{
    if (!s_inited || text == NULL || s_mutex == NULL) return false;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;

    ai_answer_item_t *slot = &s_buffer[s_head];
    slot->timestamp = (uint32_t)time(NULL);
    slot->is_read = false;
    memset(slot->content, 0, AI_ANSWER_CONTENT_MAX_LEN);
    size_t len = strlen(text);
    if (len >= AI_ANSWER_CONTENT_MAX_LEN)
        len = AI_ANSWER_CONTENT_MAX_LEN - 1;
    memcpy(slot->content, text, len);
    slot->content[len] = '\0';

    s_head = (s_head + 1) % AI_ANSWER_STORE_CAPACITY;
    if (s_count < AI_ANSWER_STORE_CAPACITY) s_count++;
    s_refresh_needed = true;
    xSemaphoreGive(s_mutex);
    return true;
}

bool ai_answer_store_get_and_clear_refresh_flag(void)
{
    bool v = s_refresh_needed;
    s_refresh_needed = false;
    return v;
}

ai_answer_item_t *ai_answer_store_get_by_index(int index)
{
    if (!s_inited || s_mutex == NULL || index < 0 || index >= s_count) return NULL;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return NULL;
    int cap = AI_ANSWER_STORE_CAPACITY;
    int slot = (s_head - 1 - index + cap) % cap;
    if (slot < 0) slot += cap;
    memcpy(&s_get_copy, &s_buffer[slot], sizeof(ai_answer_item_t));
    xSemaphoreGive(s_mutex);
    return &s_get_copy;
}

int ai_answer_store_get_count(void)
{
    if (!s_inited || s_mutex == NULL) return 0;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return 0;
    int n = s_count;
    xSemaphoreGive(s_mutex);
    return n;
}

int ai_answer_store_get_unread_count(void)
{
    if (!s_inited || s_mutex == NULL) return 0;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return 0;
    int n = 0;
    for (int i = 0; i < s_count; i++) {
        int cap = AI_ANSWER_STORE_CAPACITY;
        int slot = (s_head - 1 - i + cap) % cap;
        if (slot < 0) slot += cap;
        if (!s_buffer[slot].is_read) n++;
    }
    xSemaphoreGive(s_mutex);
    return n;
}

bool ai_answer_store_mark_read(int index)
{
    if (!s_inited || s_mutex == NULL || index < 0 || index >= s_count) return false;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    int cap = AI_ANSWER_STORE_CAPACITY;
    int slot = (s_head - 1 - index + cap) % cap;
    if (slot < 0) slot += cap;
    s_buffer[slot].is_read = true;
    xSemaphoreGive(s_mutex);
    return true;
}

bool ai_answer_store_remove(int index)
{
    if (!s_inited || s_mutex == NULL || index < 0 || index >= s_count) return false;
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    int cap = AI_ANSWER_STORE_CAPACITY;
    for (int j = 0; j < index; j++) {
        int to   = (s_head - 1 - j + cap) % cap;
        int from = (s_head - 2 - j + cap) % cap;
        if (to < 0) to += cap;
        if (from < 0) from += cap;
        memcpy(&s_buffer[to], &s_buffer[from], sizeof(ai_answer_item_t));
    }
    s_count--;
    xSemaphoreGive(s_mutex);
    return true;
}
