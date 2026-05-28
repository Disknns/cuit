/**
 * @file ai_llm.c
 * @brief ESP32 直连 DeepSeek Chat API（HTTPS），请求体与响应解析
 */

#include "ai_llm.h"
#include "sdkconfig.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE)
#include "esp_crt_bundle.h"
#endif
#include <string.h>
#include <stdlib.h>

static const char *TAG = "AI_LLM";

#ifndef CONFIG_AI_LLM_API_KEY
#define CONFIG_AI_LLM_API_KEY ""
#endif

/* DeepSeek API Key 通过 menuconfig 配置，避免把密钥提交到版本库。 */
#define AI_LLM_API_KEY    CONFIG_AI_LLM_API_KEY

#define DEEPSEEK_URL      "https://api.deepseek.com/v1/chat/completions"
#define RESP_BUF_SIZE     2048
#define REQUEST_TIMEOUT_MS 30000
/** 设备端显示单条上限字数，超过部分在本地截断 */
#define AI_REPLY_MAX_CHARS  70

typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
} resp_ctx_t;

static SemaphoreHandle_t s_ai_llm_mux = NULL;

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    resp_ctx_t *ctx = (resp_ctx_t *)evt->user_data;
    switch (evt->event_id) {
    case HTTP_EVENT_ON_DATA:
        if (ctx && ctx->buf && evt->data_len > 0) {
            size_t to_copy = evt->data_len;
            if (ctx->len + to_copy >= ctx->cap)
                to_copy = ctx->cap - ctx->len - 1;
            if (to_copy > 0) {
                memcpy(ctx->buf + ctx->len, evt->data, to_copy);
                ctx->len += to_copy;
                ctx->buf[ctx->len] = '\0';
            }
        }
        break;
    default:
        break;
    }
    return ESP_OK;
}

bool ai_llm_fetch(const char *question, char *out_buf, size_t out_len)
{
    if (!question || !out_buf || out_len == 0)
        return false;
    if (AI_LLM_API_KEY[0] == '\0') {
        ESP_LOGE(TAG, "DeepSeek API key is not configured");
        return false;
    }

    if (s_ai_llm_mux == NULL)
        s_ai_llm_mux = xSemaphoreCreateMutex();
    if (s_ai_llm_mux == NULL || xSemaphoreTake(s_ai_llm_mux, portMAX_DELAY) != pdTRUE)
        return false;

    size_t qlen = strlen(question);
    ESP_LOGI(TAG, "send question (%u bytes): %s", (unsigned)qlen, question);
    /* 若串口显示乱码，请将终端编码设为 UTF-8。「什么是IP」UTF-8 约 15 字节 */
    if (qlen > 0 && qlen <= 24) {
        ESP_LOGI(TAG, "  hex: %02X %02X %02X %02X %02X %02X ...",
            (unsigned)(unsigned char)question[0], (unsigned)(unsigned char)question[1],
            (unsigned)(unsigned char)question[2], (unsigned)(unsigned char)question[3],
            (unsigned)(unsigned char)question[4], (unsigned)(unsigned char)question[5]);
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) {
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }
    cJSON_AddStringToObject(root, "model", "deepseek-chat");
    cJSON *messages = cJSON_AddArrayToObject(root, "messages");
    if (!messages) {
        cJSON_Delete(root);
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }
    /* system prompt：严格要求 70 字以内、纯文本，便于设备屏显 */
    cJSON *sys_msg = cJSON_CreateObject();
    if (sys_msg) {
        cJSON_AddStringToObject(sys_msg, "role", "system");
        cJSON_AddStringToObject(sys_msg, "content",
            "你必须在70字以内回答，超过部分不会被显示。只输出纯文本，不要Markdown、不要列表符号、不要换行。直接给出简短答案。");
        cJSON_AddItemToArray(messages, sys_msg);
    }
    cJSON *msg = cJSON_CreateObject();
    if (!msg) {
        cJSON_Delete(root);
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }
    cJSON_AddStringToObject(msg, "role", "user");
    cJSON_AddStringToObject(msg, "content", question);
    cJSON_AddItemToArray(messages, msg);
    /* 约 70 个汉字 ≈ 100 tokens，硬上限避免超长回复 */
    cJSON_AddNumberToObject(root, "max_tokens", 100);

    char *body_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!body_str) {
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }

    static char resp_buf[RESP_BUF_SIZE];
    resp_ctx_t ctx = {
        .buf = resp_buf,
        .cap = sizeof(resp_buf),
        .len = 0,
    };
    resp_buf[0] = '\0';

    esp_http_client_config_t cfg = {
        .url                       = DEEPSEEK_URL,
        .method                    = HTTP_METHOD_POST,
        .timeout_ms                = REQUEST_TIMEOUT_MS,
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE)
        .crt_bundle_attach         = esp_crt_bundle_attach,
#else
        .skip_cert_common_name_check = true,
#endif
        .event_handler             = http_event_handler,
        .user_data                 = &ctx,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        free(body_str);
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Authorization", "Bearer " AI_LLM_API_KEY);
    esp_http_client_set_post_field(client, body_str, (int)strlen(body_str));

    esp_err_t err = esp_http_client_perform(client);
    free(body_str);

    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }
    if (status < 200 || status >= 300) {
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }

    cJSON *res = cJSON_ParseWithLength(resp_buf, ctx.len);
    if (!res) {
        xSemaphoreGive(s_ai_llm_mux);
        return false;
    }

    cJSON *choices = cJSON_GetObjectItem(res, "choices");
    cJSON *first = choices && cJSON_IsArray(choices) ? cJSON_GetArrayItem(choices, 0) : NULL;
    cJSON *message = first ? cJSON_GetObjectItem(first, "message") : NULL;
    cJSON *content = message ? cJSON_GetObjectItem(message, "content") : NULL;

    bool ok = false;
    if (content && cJSON_IsString(content) && content->valuestring) {
        const unsigned char *s = (const unsigned char *)content->valuestring;
        size_t raw_len = strlen((const char *)s);
        ESP_LOGI(TAG, "DeepSeek raw (%u bytes): %s", (unsigned)raw_len, (const char *)s);
        /* 边读边写，遇到嵌入的 \\0 跳过不当作结尾，避免只得到“聊天记”等截断 */
        size_t i = 0, w = 0;
        int chars = 0;
        while (chars < AI_REPLY_MAX_CHARS && w < out_len - 1 && i < RESP_BUF_SIZE) {
            if (s[i] == '\0') {
                i++;
                continue;
            }
            int ch_len = 1;
            if      ((s[i] & 0x80) == 0)    ch_len = 1;
            else if ((s[i] & 0xE0) == 0xC0) ch_len = 2;
            else if ((s[i] & 0xF0) == 0xE0) ch_len = 3;
            else if ((s[i] & 0xF8) == 0xF0) ch_len = 4;
            if (w + ch_len > out_len - 1 || i + ch_len > RESP_BUF_SIZE)
                break;
            for (int k = 0; k < ch_len; k++)
                out_buf[w++] = (char)s[i++];
            chars++;
        }
        if (w > 0) {
            out_buf[w] = '\0';
            ok = true;
        }
    }

    cJSON_Delete(res);
    xSemaphoreGive(s_ai_llm_mux);
    return ok;
}
