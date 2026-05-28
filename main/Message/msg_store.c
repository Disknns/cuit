/**
 * @file msg_store.c
 * @brief 消息存储：基于 RAM 的定长环形缓冲区，FIFO，Mutex 保护
 */

#include "msg_store.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include <time.h>

static const char *TAG = "msg_store";

static pager_msg_t s_buffer[MSG_STORE_CAPACITY];
static int s_head;   /* 下次写入位置 */
static int s_count;  /* 当前有效条数 */
static SemaphoreHandle_t s_mutex;
static bool s_inited;
static volatile bool s_refresh_needed; /* 有新消息写入，UI 需刷新列表 */

/* 供 get_by_index 返回的拷贝，避免返回指向可能被写覆盖的槽 */
static pager_msg_t s_get_copy;

void msg_store_init(void)
{
    if (s_inited) {
        return;
    }
    memset(s_buffer, 0, sizeof(s_buffer));
    s_head  = 0;
    s_count = 0;
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        ESP_LOGE(TAG, "create mutex failed");
        return;
    }
    s_refresh_needed = false;
    s_inited = true;
    ESP_LOGI(TAG, "msg_store init ok, cap=%d", MSG_STORE_CAPACITY);
}

bool msg_store_add(const char *text)
{
    if (!s_inited || text == NULL || s_mutex == NULL) {
        return false;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return false;
    }

    pager_msg_t *slot = &s_buffer[s_head];
    slot->timestamp = (uint32_t)time(NULL);
    slot->is_read   = false;
    strncpy(slot->content, text, MSG_CONTENT_MAX_LEN - 1);
    slot->content[MSG_CONTENT_MAX_LEN - 1] = '\0';

    s_head = (s_head + 1) % MSG_STORE_CAPACITY;
    if (s_count < MSG_STORE_CAPACITY) {
        s_count++;
    }
    s_refresh_needed = true;

    xSemaphoreGive(s_mutex);
    return true;
}

bool msg_store_get_and_clear_refresh_flag(void)
{
    bool v = s_refresh_needed;
    s_refresh_needed = false;
    return v;
}

pager_msg_t *msg_store_get_by_index(int index)
{
    if (!s_inited || s_mutex == NULL || index < 0 || index >= s_count) {
        return NULL;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return NULL;
    }

    /* 逻辑索引 0 = 最新 = (s_head - 1 + CAP) % CAP */
    int cap = MSG_STORE_CAPACITY;
    int slot = (s_head - 1 - index + cap) % cap;
    if (slot < 0) {
        slot += cap;
    }
    memcpy(&s_get_copy, &s_buffer[slot], sizeof(pager_msg_t));
    xSemaphoreGive(s_mutex);
    return &s_get_copy;
}

int msg_store_get_count(void)
{
    if (!s_inited || s_mutex == NULL) {
        return 0;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return 0;
    }
    int n = s_count;
    xSemaphoreGive(s_mutex);
    return n;
}

int msg_store_get_unread_count(void)
{
    if (!s_inited || s_mutex == NULL) {
        return 0;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return 0;
    }
    int n = 0;
    for (int i = 0; i < s_count; i++) {
        int cap = MSG_STORE_CAPACITY;
        int slot = (s_head - 1 - i + cap) % cap;
        if (slot < 0) slot += cap;
        if (!s_buffer[slot].is_read) {
            n++;
        }
    }
    xSemaphoreGive(s_mutex);
    return n;
}

bool msg_store_mark_read(int index)
{
    if (!s_inited || s_mutex == NULL || index < 0 || index >= s_count) {
        return false;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return false;
    }
    int cap = MSG_STORE_CAPACITY;
    int slot = (s_head - 1 - index + cap) % cap;
    if (slot < 0) {
        slot += cap;
    }
    s_buffer[slot].is_read = true;
    xSemaphoreGive(s_mutex);
    return true;
}

bool msg_store_remove(int index)
{
    if (!s_inited || s_mutex == NULL || index < 0 || index >= s_count) {
        return false;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        return false;
    }
    int cap = MSG_STORE_CAPACITY;
    /* 将逻辑下标 1..k 的内容依次移到 0..k-1，即删掉逻辑 index 的那条 */
    for (int j = 0; j < index; j++) {
        int to   = (s_head - 1 - j + cap) % cap;
        int from = (s_head - 2 - j + cap) % cap;
        if (to < 0) to += cap;
        if (from < 0) from += cap;
        memcpy(&s_buffer[to], &s_buffer[from], sizeof(pager_msg_t));
    }
    s_count--;
    xSemaphoreGive(s_mutex);
    return true;
}
