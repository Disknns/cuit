/*
 * Smart Monitor Firmware (Refactored)
 * 平台: ESP32-S3
 * 硬件: ILI9341 LCD (8080并口), XPT2046 Touch, I2C (AHT20, BMP280, BH1750)
 *
 * main 只负责：初始化、创建按键/触摸/主逻辑任务、WiFi 与 Web 启动。
 * 按键 → button.c/h   主逻辑与状态 → main_logic.c/h + state.c/h   触摸 → touch.c/h
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"

#include "i2cdev.h"
#include "touch.h"
#include "state.h"
#include "button.h"
#include "main_logic.h"
#include "wifi.h"
#include "udp_discovery.h"
#include "lcd.h"
#include "font_driver.h"
#include "msg_store.h"
#include "ai_answer_store.h"
#include "audio.h"

static const char *TAG = "SMART_MONITOR";

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    ESP_ERROR_CHECK(i2cdev_init());

    lcd_init();
    font_init();
    msg_store_init();
    ai_answer_store_init();
    audio_init();

    ESP_LOGI(TAG, "Hardware Initialized, Starting Tasks...");

    xTaskCreate(button_task, "btn_task", 2048, NULL, 5, NULL);
    xTaskCreate(touch_task, "touch_task", 4096, NULL, 10, NULL);
    xTaskCreate(main_logic_task, "main_ui", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "Starting WiFi...");
    wifi_init_sta();
    initialize_sntp();

    EventBits_t bits = xEventGroupWaitBits(
        wifi_get_event_group(), WIFI_CONNECTED_BIT,
        pdFALSE, pdFALSE, pdMS_TO_TICKS(10000)
    );
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "WiFi Connected! Starting Web Server...");
        start_webserver();
        udp_discovery_start();
    } else {
        ESP_LOGE(TAG, "WiFi Connect Failed, Web Server skipped.");
    }

    xEventGroupWaitBits(
        wifi_get_event_group(), WIFI_CONNECTED_BIT,
        pdFALSE, pdFALSE, portMAX_DELAY
    );

    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip_info;
    esp_netif_get_ip_info(netif, &ip_info);

    ESP_LOGW(TAG, "\n");
    ESP_LOGW(TAG, "#######################################################");
    ESP_LOGW(TAG, "##               系统启动完成 (System Ready)         ##");
    ESP_LOGW(TAG, "## ------------------------------------------------- ##");
    ESP_LOGW(TAG, "##  网页:  http://" IPSTR "   ##", IP2STR(&ip_info.ip));
    ESP_LOGW(TAG, "#######################################################");
    ESP_LOGW(TAG, "\n");
}
