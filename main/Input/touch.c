#include "sdkconfig.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "touch.h"
#include "state.h"

static const char *TAG = "TOUCH";

// ================= 全局变量 =================
spi_device_handle_t tp_spi_handle;
_m_tp_dev tp_dev = {0};

// ================= 校准参数=================
// 原始数据分析结论：
// Raw_Y 控制水平方向 (Left: ~3780, Right: ~300)
// Raw_X 控制垂直方向 (Bottom: ~3640, Top: ~305)

#define TP_RAW_HOR_LEFT    3780  // 左边 (Raw Y)
#define TP_RAW_HOR_RIGHT   300   // 右边 (Raw Y)
#define TP_RAW_VER_BOT     3640  // 下边 (Raw X)
#define TP_RAW_VER_TOP     305   // 上边 (Raw X)

#define SCREEN_W 320
#define SCREEN_H 240

// ================= 底层 SPI 通信 =================
static uint16_t TP_Read_AD(uint8_t CMD) {
    uint8_t tx_data[3] = {CMD, 0, 0};
    uint8_t rx_data[3] = {0};
    spi_transaction_t t = { .length = 24, .tx_buffer = tx_data, .rx_buffer = rx_data };
    spi_device_polling_transmit(tp_spi_handle, &t);
    return ((rx_data[1] << 8) | rx_data[2]) >> 3;
}

#define READ_TIMES 5
#define LOST_VAL 1
static uint16_t TP_Read_XOY(uint8_t xy) {
    uint16_t i, j, temp;
    uint16_t buf[READ_TIMES];
    uint32_t sum = 0;
    
    for(i = 0; i < READ_TIMES; i++) {
        buf[i] = TP_Read_AD(xy);
        esp_rom_delay_us(10); 
    }
    
    for(i = 0; i < READ_TIMES - 1; i++) {
        for(j = i + 1; j < READ_TIMES; j++) {
            if(buf[i] > buf[j]) {
                temp = buf[i]; buf[i] = buf[j]; buf[j] = temp;
            }
        }
    }
    for(i = LOST_VAL; i < READ_TIMES - LOST_VAL; i++) sum += buf[i];
    temp = sum / (READ_TIMES - 2 * LOST_VAL);
    return temp;
}

static uint8_t TP_Read_XY2(uint16_t *x, uint16_t *y) {
    uint16_t x1, x2, y1, y2;
    
    // 读取 Raw X (实际对应屏幕垂直方向)
    x1 = TP_Read_XOY(0xD0); 
    x2 = TP_Read_XOY(0xD0);
    x1 = (x1+x2)/2;

    // 读取 Raw Y (实际对应屏幕水平方向)
    y1 = TP_Read_XOY(0x90);
    y2 = TP_Read_XOY(0x90);
    y1 = (y1+y2)/2;
    
    *x = x1;
    *y = y1;
    return 1;
}

// 整数映射函数
long map_long(long x, long in_min, long in_max, long out_min, long out_max) {
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

// ================= 核心功能 =================
void TP_Init(void) {
    gpio_config_t irq_conf = { (1ULL << TP_PIN_NUM_IRQ), GPIO_MODE_INPUT, GPIO_PULLUP_ENABLE, GPIO_INTR_DISABLE };
    gpio_config(&irq_conf);

    spi_bus_config_t buscfg = {
        .miso_io_num = TP_PIN_NUM_MISO,
        .mosi_io_num = TP_PIN_NUM_MOSI,
        .sclk_io_num = TP_PIN_NUM_CLK,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 32
    };
    if (spi_bus_initialize(TP_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO) != ESP_OK) {}

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 1 * 1000 * 1000, .mode = 0, .spics_io_num = TP_PIN_NUM_CS, .queue_size = 1
    };
    ESP_ERROR_CHECK(spi_bus_add_device(TP_SPI_HOST, &devcfg, &tp_spi_handle));

    tp_dev.sta = 0;
    ESP_LOGI(TAG, "Touch Init Done (Swapped & Calibrated).");
}

void TP_Scan(uint8_t mode) {
    if (gpio_get_level(TP_PIN_NUM_IRQ) == 0) {
        uint16_t raw_x, raw_y;
        if (TP_Read_XY2(&raw_x, &raw_y)) {
            
            // ============================================================
            // 核心映射逻辑 (已修正 XY 交换与原点)
            // ============================================================
            
            // 1. 计算 屏幕 X (水平)
            // 使用 Raw Y 数据 (3780->0, 300->320)
            long sx = map_long(raw_y, TP_RAW_HOR_LEFT, TP_RAW_HOR_RIGHT, 0, SCREEN_W);
            
            // 2. 计算 屏幕 Y (垂直)
            // 使用 Raw X 数据 (3640->0, 305->240)
            long sy = map_long(raw_x, TP_RAW_VER_BOT, TP_RAW_VER_TOP, 0, SCREEN_H);

            // 调试：RawX 是垂直源数据，RawY 是水平源数据
            ESP_LOGI(TAG, "Raw(Vert,Hor):[%d,%d] -> Screen:[%ld,%ld]", raw_x, raw_y, sx, sy);

            // 3. 严格限制范围 (Clamp)
            if(sx < 0) sx = 0;
            if(sx > SCREEN_W) sx = SCREEN_W;
            if(sy < 0) sy = 0;
            if(sy > SCREEN_H) sy = SCREEN_H;
            
            tp_dev.x[0] = (uint16_t)sx;
            tp_dev.y[0] = (uint16_t)sy;
            
            if ((tp_dev.sta & TP_PRES_DOWN) == 0) tp_dev.sta = TP_PRES_DOWN | TP_CATH_PRES;
        }
    } else {
        if (tp_dev.sta & TP_PRES_DOWN) tp_dev.sta &= ~TP_PRES_DOWN;
    }
}

// ================= 触摸交互与任务（从 main 合并） =================
static uint32_t last_touch_time = 0;

static void process_touch_interaction(void)
{
    uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
    if (current_time - last_touch_time < 150) {
        return;
    }

    uint16_t raw_x = tp_dev.x[0];
    uint16_t raw_y = tp_dev.y[0];
    uint16_t y;

    if (raw_y > 240) y = 0;
    else y = 240 - raw_y;

    ESP_LOGI(TAG, "Fixed: Y=%d (RawY=%d)", y, raw_y);

    bool state_changed = false;
    switch (current_page) {
        case PAGE_HOME:
            if (y > 55 && y < 112) {
                current_page = PAGE_SENSORS;
                state_changed = true;
            } else if (y >= 112 && y < 172) {
                current_page = PAGE_LEVEL;
                state_changed = true;
            } else if (y >= 172 && y < 240) {
                current_page = PAGE_AI_ANSWER;
                state_changed = true;
            }
            break;

        case PAGE_SENSORS:
        case PAGE_LEVEL:
            if (y > 180) {
                current_page = PAGE_HOME;
                state_changed = true;
                ESP_LOGI(TAG, "Back Button Pressed!");
            }
            break;

        case PAGE_AI_ANSWER:
            if (y > 180) {
                current_page = PAGE_HOME;
                state_changed = true;
                ESP_LOGI(TAG, "Back from AI answer");
            }
            break;

        case PAGE_HOME2:
            /* 第二屏无 BACK 条，仅三项触摸；返回第一屏由按键45在最下项再按完成 */
            if (y > 55 && y < 112) {
                current_page = PAGE_IMAGE;
                state_changed = true;
            } else if (y >= 172 && y < 240) {
                current_page = PAGE_SETTINGS;
                state_changed = true;
            }
            break;

        case PAGE_IMAGE:
            if (y > 180) {
                current_page = PAGE_HOME2;
                state_changed = true;
                ESP_LOGI(TAG, "Back from message");
            }
            break;

        case PAGE_SETTINGS:
            if (y > 180) {
                current_page = PAGE_HOME2;
                state_changed = true;
                ESP_LOGI(TAG, "Back from settings");
            }
            break;

        case PAGE_GAME_MENU:
            /* 游戏菜单：暂时仅支持通过底部 BACK 条返回第二屏首页，具体游戏启动靠物理按键 */
            if (y > 180) {
                current_page = PAGE_HOME2;
                state_changed = true;
                ESP_LOGI(TAG, "Back from game menu");
            }
            break;

        case PAGE_GAME_TILT:
            /* 体感已并入游戏菜单第二页，此处不应到达；若到达则 BACK 回游戏菜单 */
            if (y > 180) {
                current_page = PAGE_GAME_MENU;
                state_changed = true;
            }
            break;

        case PAGE_GAME_BIRD:
            /* 游戏运行页：目前不使用触摸输入，完全由按键 + game_task 控制 */
            break;
    }

    if (state_changed) last_touch_time = current_time;
}

void touch_task(void *arg)
{
    TP_Init();
    while (1) {
        TP_Scan(0);
        if (tp_dev.sta & TP_PRES_DOWN) {
            /* 任意触摸都算用户活动（用于息屏/唤醒） */
            g_user_activity_flag = true;
            /* 息屏时：触摸仅用于唤醒，不触发页面交互 */
            if (!g_screen_off) {
                process_touch_interaction();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}