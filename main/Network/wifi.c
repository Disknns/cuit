/*
 * WiFi、SNTP、Web Server 实现
 *
 * 功能概览：
 * 1. 首选 STA 模式连接 WiFi，SSID/密码存放在 NVS（名称空间 "wifi_config"）。
 * 2. 启动时从 NVS 读取配置，若为空或在超时时间内连接失败，则进入 AP 配网模式：
 *    - AP SSID: "ESP32-Setup"，开放网络（无密码）
 *    - 在 AP 下启动一个简单的 HTTP Server，根路径 "/" 提供配网页面；
 *      提交 SSID/密码到 "/save" 后写入 NVS 并 esp_restart()。
 * 3. STA 模式连上路由器后，由 main.c 再调用 start_webserver() 启动环境监测页面。
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_sntp.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "wifi.h"
#include "sensor.h"
#include "web_server.h"

static const char *TAG = "WIFI";

/** NVS 名称空间与键名 */
#define WIFI_NVS_NAMESPACE   "wifi_config"
#define WIFI_NVS_KEY_SSID    "ssid"
#define WIFI_NVS_KEY_PASS    "pass"

/** STA 连接超时时间（毫秒），超过后自动切换 AP 配网模式 */
#define WIFI_STA_CONNECT_TIMEOUT_MS  15000

/** AP 配网模式参数 */
#define WIFI_AP_SSID         "ESP32-Setup"
#define WIFI_AP_CHANNEL      1
#define WIFI_AP_MAX_CONN     4

/** 预设 WiFi（优先尝试）。如不需要可将 SSID 置空字符串 ""。 */
#define WIFI_PRESET_SSID     "Xiaomi_392F"
#define WIFI_PRESET_PASS     "368014458970"

static EventGroupHandle_t s_wifi_event_group;
static httpd_handle_t     s_config_httpd = NULL;  /* AP 配网 HTTP Server 句柄 */
static esp_netif_t       *s_ap_netif = NULL;      /* AP 模式网络接口（用于 192.168.4.1 / DHCP） */

/* -------------------------- 实用工具：URL 解码 -------------------------- */

/**
 * 对 application/x-www-form-urlencoded 简单 URL 解码：
 * - 将 '+' 转为空格
 * - 支持 %HH 十六进制转义
 */
static void url_decode(char *str)
{
    char *src = str;
    char *dst = str;

    while (*src) {
        if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else if (*src == '%' && src[1] && src[2]) {
            char hex[3] = { src[1], src[2], 0 };
            *dst++ = (char) strtol(hex, NULL, 16);
            src += 3;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

/* -------------------------- NVS 读写 WiFi 配置 -------------------------- */

static esp_err_t wifi_load_creds(char *ssid, size_t ssid_len,
                                 char *pass, size_t pass_len,
                                 bool *has_creds)
{
    if (!ssid || !pass || !has_creds) return ESP_ERR_INVALID_ARG;

    *has_creds = false;
    nvs_handle_t nvh;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &nvh);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS open (read) failed: %s", esp_err_to_name(err));
        return err;
    }

    size_t ssid_size = ssid_len;
    size_t pass_size = pass_len;
    err = nvs_get_str(nvh, WIFI_NVS_KEY_SSID, ssid, &ssid_size);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No SSID in NVS (%s)", esp_err_to_name(err));
        nvs_close(nvh);
        return err;
    }

    err = nvs_get_str(nvh, WIFI_NVS_KEY_PASS, pass, &pass_size);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No PASS in NVS (%s)", esp_err_to_name(err));
        nvs_close(nvh);
        return err;
    }

    nvs_close(nvh);
    if (ssid_size > 1) {
        *has_creds = true;
        ESP_LOGI(TAG, "Loaded WiFi creds from NVS: ssid=\"%s\"", ssid);
    }
    return ESP_OK;
}

static esp_err_t wifi_save_creds(const char *ssid, const char *pass)
{
    if (!ssid || !pass) return ESP_ERR_INVALID_ARG;

    nvs_handle_t nvh;
    esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &nvh);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS open (write) failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_ERROR_CHECK_WITHOUT_ABORT(nvs_set_str(nvh, WIFI_NVS_KEY_SSID, ssid));
    ESP_ERROR_CHECK_WITHOUT_ABORT(nvs_set_str(nvh, WIFI_NVS_KEY_PASS, pass));
    err = nvs_commit(nvh);
    nvs_close(nvh);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Saved WiFi creds to NVS (ssid=\"%s\")", ssid);
    } else {
        ESP_LOGE(TAG, "Failed to commit WiFi creds: %s", esp_err_to_name(err));
    }
    return err;
}

/* -------------------------- AP 配网 HTTP Server -------------------------- */

/** 配网页面：简易 HTML 表单，提交到 /save */
static esp_err_t config_root_get_handler(httpd_req_t *req)
{
    static const char *page =
        "<!DOCTYPE html><html><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>ESP32 WiFi 配网</title>"
        "<style>"
        "body{font-family:Arial;background:#1a1a1a;color:#fff;padding:20px;text-align:center;}"
        "h1{color:#f39c12;}"
        "form{max-width:320px;margin:0 auto;text-align:left;}"
        "label{display:block;margin-top:12px;margin-bottom:4px;}"
        "input{width:100%;padding:8px;border-radius:4px;border:1px solid #555;background:#333;color:#fff;}"
        "button{margin-top:16px;width:100%;padding:10px;border:none;border-radius:4px;background:#27ae60;color:#fff;font-size:16px;}"
        "</style></head><body>"
        "<h1>ESP32 WiFi 配网</h1>"
        "<form method='POST' action='/save'>"
        "<label>WiFi SSID</label>"
        "<input name='ssid' maxlength='31' required />"
        "<label>WiFi 密码</label>"
        "<input name='pass' type='password' maxlength='63' />"
        "<button type='submit'>保存并重启</button>"
        "</form></body></html>";

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
}

/** 解析 form-urlencoded 内容中的键值，例如 "ssid=" / "pass=" */
static void form_get_value(const char *body, const char *key,
                           char *out, size_t out_len)
{
    if (!body || !key || !out || out_len == 0) return;

    size_t key_len = strlen(key);
    const char *p = strstr(body, key);
    if (!p) {
        out[0] = '\0';
        return;
    }
    p += key_len; /* 跳过 key 本身，如 "ssid=" */

    size_t i = 0;
    while (*p && *p != '&' && i + 1 < out_len) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    url_decode(out);
}

/** /save 处理：保存 SSID/PASS 到 NVS 并重启 */
static esp_err_t config_save_post_handler(httpd_req_t *req)
{
    int total = req->content_len;
    if (total <= 0 || total > 512) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid content length");
        return ESP_FAIL;
    }

    char body[513];
    int received = 0;
    while (received < total) {
        int ret = httpd_req_recv(req, body + received, total - received);
        if (ret <= 0) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to receive body");
            return ESP_FAIL;
        }
        received += ret;
    }
    body[received] = '\0';

    char ssid[33] = {0};
    char pass[65] = {0};
    form_get_value(body, "ssid=", ssid, sizeof(ssid));
    form_get_value(body, "pass=", pass, sizeof(pass));

    if (strlen(ssid) == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID is required");
        return ESP_FAIL;
    }

    esp_err_t save_err = wifi_save_creds(ssid, pass);
    if (save_err == ESP_OK) {
        ESP_LOGI(TAG, "Provisioning saved (ssid=\"%s\", pass_len=%u). Rebooting...",
                 ssid, (unsigned)strlen(pass));
    } else {
        ESP_LOGE(TAG, "Provisioning save failed: %s", esp_err_to_name(save_err));
    }

    const char *resp =
        "<!DOCTYPE html><html><head><meta charset='utf-8'></head>"
        "<body style='background:#1a1a1a;color:#fff;text-align:center;padding:20px;'>"
        "<h2>配置已保存，设备将重启...</h2>"
        "</body></html>";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);

    /* 给浏览器一点时间发送响应，然后重启 */
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
    return ESP_OK;
}

static void start_config_http_server(void)
{
    if (s_config_httpd) {
        return;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 4096;

    ESP_LOGI(TAG, "Starting config server on port %d", config.server_port);
    if (httpd_start(&s_config_httpd, &config) == ESP_OK) {
        httpd_uri_t root = {
            .uri      = "/",
            .method   = HTTP_GET,
            .handler  = config_root_get_handler,
            .user_ctx = NULL,
        };
        httpd_uri_t save = {
            .uri      = "/save",
            .method   = HTTP_POST,
            .handler  = config_save_post_handler,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(s_config_httpd, &root);
        httpd_register_uri_handler(s_config_httpd, &save);
    } else {
        ESP_LOGE(TAG, "Error starting config server");
        s_config_httpd = NULL;
    }
}

/* -------------------------- WiFi 模式切换与事件 -------------------------- */

static void start_ap_config_mode(void)
{
    ESP_LOGW(TAG, "Entering AP config mode (SSID=\"%s\")", WIFI_AP_SSID);

    esp_wifi_stop();
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));

    wifi_config_t ap_cfg = { 0 };
    strncpy((char *)ap_cfg.ap.ssid, WIFI_AP_SSID, sizeof(ap_cfg.ap.ssid) - 1);
    ap_cfg.ap.ssid_len       = strlen(WIFI_AP_SSID);
    ap_cfg.ap.channel        = WIFI_AP_CHANNEL;
    ap_cfg.ap.authmode       = WIFI_AUTH_OPEN;
    ap_cfg.ap.max_connection = WIFI_AP_MAX_CONN;
    ap_cfg.ap.beacon_interval = 100;

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    start_config_http_server();
}

static void event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
        /* 手机/电脑连上 AP 热点成功 */
        wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)event_data;
        ESP_LOGI(TAG, "AP client connected, MAC=" MACSTR ", aid=%d",
                 MAC2STR(event->mac), event->aid);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *)event_data;
        ESP_LOGI(TAG, "AP client disconnected, MAC=" MACSTR ", aid=%d",
                 MAC2STR(event->mac), event->aid);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        /* 让 wifi_init_sta 中的等待逻辑去处理超时与重试，这里只简单打印 */
        ESP_LOGW(TAG, "WiFi disconnected");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "=============================================");
        ESP_LOGI(TAG, "网站访问地址: http://" IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "=============================================");
        if (s_wifi_event_group) {
            xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        }
    }
}

/* -------------------------- STA 连接封装：尝试一个 SSID/PASS -------------------------- */

/**
 * 使用指定的 SSID/PASS 以 STA 模式连接一次路由器。
 * 返回 true 表示在 WIFI_STA_CONNECT_TIMEOUT_MS 内成功拿到 IP。
 */
static bool wifi_try_connect_sta(const char *ssid, const char *pass)
{
    if (!ssid || ssid[0] == '\0') {
        return false;
    }

    wifi_config_t wifi_config = { 0 };
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    if (pass) {
        strncpy((char *)wifi_config.sta.password, pass, sizeof(wifi_config.sta.password) - 1);
    }
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    /* 确保切回 STA 模式并应用配置（多次尝试之间可以安全重复调用） */
    esp_wifi_stop();  /* 若尚未 start 会返回错误，直接忽略即可 */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_ps(WIFI_PS_NONE);

    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

    EventBits_t bits = xEventGroupWaitBits(
        s_wifi_event_group, WIFI_CONNECTED_BIT,
        pdFALSE, pdFALSE,
        pdMS_TO_TICKS(WIFI_STA_CONNECT_TIMEOUT_MS));

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "WiFi STA connected: ssid=\"%s\"", ssid);
        return true;
    }

    ESP_LOGW(TAG, "WiFi STA connect failed/timeout for ssid=\"%s\"", ssid);
    return false;
}

void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    /* 创建默认 STA/AP 网络接口。
     * - STA：用于连接路由器获取局域网 IP
     * - AP ：用于配网热点（默认 192.168.4.1，并提供 DHCP）
     *
     * 之前只创建了 STA，进入 AP 模式后手机可能无法获取正确网关，从而打不开 192.168.4.1。
     */
    esp_netif_create_default_wifi_sta();
    if (s_ap_netif == NULL) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, NULL));

    /* 1. 优先尝试预设 WiFi（WIFI_PRESET_SSID / WIFI_PRESET_PASS） */
    if (WIFI_PRESET_SSID[0] != '\0') {
        ESP_LOGI(TAG, "Trying preset WiFi SSID=\"%s\"", WIFI_PRESET_SSID);
        if (wifi_try_connect_sta(WIFI_PRESET_SSID, WIFI_PRESET_PASS)) {
            return;
        }
    }

    /* 2. 预设失败后，再尝试 NVS 中保存的 WiFi 配置 */
    char ssid[33] = {0};
    char pass[65] = {0};
    bool has_creds = false;
    wifi_load_creds(ssid, sizeof(ssid), pass, sizeof(pass), &has_creds);

    if (has_creds) {
        ESP_LOGI(TAG, "Trying WiFi creds from NVS...");
        if (wifi_try_connect_sta(ssid, pass)) {
            return;
        } else {
            ESP_LOGW(TAG, "NVS WiFi creds failed, fallback to AP config mode");
        }
    } else {
        ESP_LOGW(TAG, "No WiFi creds in NVS, starting AP config mode");
    }

    /* 没有配置或 STA 连接超时：进入 AP 配网模式 */
    start_ap_config_mode();
}

void initialize_sntp(void)
{
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_init();
    setenv("TZ", "CST-8", 1);
    tzset();
}

void start_webserver(void)
{
    /* 现在 Web Server 由 main/web_server.c 负责构建路由，这里只是包装启动 */
    web_server_start();
}

EventGroupHandle_t wifi_get_event_group(void)
{
    return s_wifi_event_group;
}
