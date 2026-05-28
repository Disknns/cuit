/*
 * LCD 驱动实现 (ILI9341 8080 并口)
 * 绘图接口与正点原子初始化序列
 */

#include <stdbool.h>
#include <string.h>
#include "lcd.h"
#include "font.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_commands.h"

#define CN_MIRROR_X  false

static esp_lcd_panel_handle_t panel_handle = NULL;
static bool s_bl_inited = false;

// -----------------------------------------------------------------------------
// 绘图实现
// -----------------------------------------------------------------------------

// 定义一个合适的缓冲区大小，例如 4KB (足够存放 320像素宽 * 6像素高)
#define LCD_FILL_BUF_SIZE  (320 * 10 * 2) 

void LCD_Fill(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
    // 如果是单个像素，直接走快捷路径（保持原逻辑）
    uint32_t size = (x2 - x1 + 1) * (y2 - y1 + 1);
    if (size == 1) {
        uint8_t data[2] = {color >> 8, color & 0xFF};
        esp_lcd_panel_draw_bitmap(panel_handle, x1, y1, x2 + 1, y2 + 1, data);
        return;
    }

    // 申请一块较小的固定缓冲区
    // 实际申请大小取：需要的总大小 和 预设最大缓冲 的较小值
    uint32_t alloc_size = (size * 2 > LCD_FILL_BUF_SIZE) ? LCD_FILL_BUF_SIZE : (size * 2);
    uint16_t *buffer = (uint16_t *)heap_caps_malloc(alloc_size, MALLOC_CAP_DMA);
    
    if (!buffer) {
        // 如果连小内存都申请不到，打印错误
        printf("LCD_Fill malloc failed!\n");
        return;
    }

    // 预先填充缓冲区为目标颜色
    uint16_t swapped_color = (color >> 8) | (color << 8);
    uint32_t pixel_count_in_buf = alloc_size / 2;
    for (int i = 0; i < pixel_count_in_buf; i++) {
        buffer[i] = swapped_color;
    }

    // 分块发送
    uint16_t w = x2 - x1 + 1;
    uint16_t h = y2 - y1 + 1;
    uint32_t total_pixels = w * h;
    uint32_t sent_pixels = 0;
    
    // 我们通过移动“当前绘制区域”的起始点来分块
    // 简单起见，这里按行处理，或者直接利用 panel_draw_bitmap 可以分次发送数据的特性
    // 但 ili9341 通用做法是多次调用 draw_bitmap 绘制子矩形
    
    // 这里采用“按块拆分矩形”的逻辑：
    uint16_t cur_y = y1;
    uint16_t remain_h = h;
    
    // 计算缓冲区最大能容纳多少完整的行 (至少1行)
    uint16_t lines_per_chunk = pixel_count_in_buf / w;
    if (lines_per_chunk == 0) lines_per_chunk = 1;

    while (remain_h > 0) {
        uint16_t chunk_h = (remain_h > lines_per_chunk) ? lines_per_chunk : remain_h;
        
        // 注意：如果是最后一块且不满缓冲区，buffer里多余的数据不影响，只要发出的坐标范围对就行
        esp_lcd_panel_draw_bitmap(panel_handle, x1, cur_y, x1 + w, cur_y + chunk_h, buffer);
        
        cur_y += chunk_h;
        remain_h -= chunk_h;
    }

    free(buffer);
}

void LCD_DrawPoint(int x, int y, uint16_t color)
{
    LCD_Fill(x, y, x, y, color);
}

void LCD_ShowChar(uint16_t x, uint16_t y, char num, uint8_t size, uint16_t fg_color, uint16_t bg_color)
{
    uint8_t temp, t1, t;
    uint16_t y0 = y;
    uint8_t c_w = size / 2;
    uint8_t c_h = size;
    uint8_t csize = (c_w / 8 + ((c_w % 8) ? 1 : 0)) * c_h;

    uint8_t index = (uint8_t)(num - ' ');
    const unsigned char *font_ptr = NULL;

    if (size == 12) {
        font_ptr = &asc2_1206[index][0];
    } else if (size == 16) {
        font_ptr = &asc2_1608[index][0];
    } else if (size == 24) {
        font_ptr = &asc2_2412[index][0];
    } else {
        return;
    }

    for (t = 0; t < csize; t++) {
        temp = font_ptr[t];
        for (t1 = 0; t1 < 8; t1++) {
            if (temp & 0x80) {
                LCD_Fill(x, y, x, y, fg_color);
            } else {
                LCD_Fill(x, y, x, y, bg_color);
            }
            temp <<= 1;
            y++;
            if ((y - y0) == size) {
                y = y0;
                x++;
                break;
            }
        }
    }
}

void LCD_ShowString(uint16_t x, uint16_t y, char *p, uint8_t size, uint16_t fg_color, uint16_t bg_color)
{
    while ((*p <= '~') && (*p >= ' ')) {
        LCD_ShowChar(x, y, *p, size, fg_color, bg_color);
        x += size / 2;
        p++;
    }
}

void LCD_ShowChinese(uint16_t x, uint16_t y, char *s, uint16_t fg_color, uint16_t bg_color)
{
    int i, k, j;
    int buffer_idx = -1;
    uint16_t x0 = x;

    for (i = 0; i < sizeof(CN_16) / sizeof(ChineseFont16); i++) {
        if (strcmp(CN_16[i].index, s) == 0) {
            buffer_idx = i;
            break;
        }
    }
    if (buffer_idx == -1) {
        return;
    }

    for (k = 0; k < 32; k++) {
        uint8_t temp = CN_16[buffer_idx].msk[k];
        for (j = 0; j < 8; j++) {
            bool is_pixel_on;
            if (CN_MIRROR_X) {
                is_pixel_on = (temp & 0x01);
                temp >>= 1;
            } else {
                is_pixel_on = (temp & 0x80);
                temp <<= 1;
            }
            LCD_Fill(x, y, x, y, is_pixel_on ? fg_color : bg_color);
            x++;
        }
        if ((k % 2) != 0) {
            x = x0;
            y++;
        }
    }
}

void LCD_ShowImage(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint8_t *data)
{
    if (!data || w == 0 || h == 0) return;
    uint32_t size = (uint32_t)w * h;
    uint16_t *buffer = (uint16_t *)heap_caps_malloc(size * sizeof(uint16_t), MALLOC_CAP_DMA);
    if (!buffer) return;
    for (uint32_t i = 0; i < size; i++) {
        uint16_t px = (uint16_t)data[i * 2] << 8 | data[i * 2 + 1];
        buffer[i] = (px >> 8) | (px << 8);
    }
    esp_lcd_panel_draw_bitmap(panel_handle, x, y, x + w, y + h, buffer);
    free(buffer);
}

void lcd_set_backlight_percent(uint8_t percent)
{
    if (!s_bl_inited) {
        /* 频率与分辨率选择需满足: freq * 2^bits <= 时钟 (~80MHz)。
         * 这里选 5kHz + 10bit: 5k * 1024 = 5.12MHz，远低于 80MHz。
         */
        ledc_timer_config_t timer = {
            .speed_mode       = LEDC_LOW_SPEED_MODE,
            .duty_resolution  = LEDC_TIMER_10_BIT,
            .timer_num        = LEDC_TIMER_0,
            .freq_hz          = 5000,
            .clk_cfg          = LEDC_AUTO_CLK,
        };
        ESP_ERROR_CHECK(ledc_timer_config(&timer));

        ledc_channel_config_t ch = {
            .gpio_num       = LCD_PIN_BL,
            .speed_mode     = LEDC_LOW_SPEED_MODE,
            .channel        = LEDC_CHANNEL_0,
            .timer_sel      = LEDC_TIMER_0,
            .duty           = 0,
            .hpoint         = 0,
            .intr_type      = LEDC_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(ledc_channel_config(&ch));
        s_bl_inited = true;
    }

    if (percent > 100) percent = 100;
    uint32_t max_duty = (1 << LEDC_TIMER_10_BIT) - 1;
    uint32_t duty = (max_duty * percent) / 100;
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}

// -----------------------------------------------------------------------------
// ILI9341 初始化序列
// -----------------------------------------------------------------------------

#define ILI9341_INIT_PARAM_MAX  16
typedef struct {
    uint8_t cmd;
    uint8_t param_len;
    uint8_t params[ILI9341_INIT_PARAM_MAX];
} ili9341_init_cmd_t;

static const ili9341_init_cmd_t s_ili9341_init_cmds[] = {
    { 0xCF, 3, { 0x00, 0xC1, 0x30 } },
    { 0xED, 4, { 0x64, 0x03, 0x12, 0x81 } },
    { 0xE8, 3, { 0x85, 0x10, 0x7A } },
    { 0xCB, 5, { 0x39, 0x2C, 0x00, 0x34, 0x02 } },
    { 0xF7, 1, { 0x20 } },
    { 0xEA, 2, { 0x00, 0x00 } },
    { 0xC0, 1, { 0x1B } },
    { 0xC1, 1, { 0x01 } },
    { 0xC5, 2, { 0x30, 0x30 } },
    { 0xC7, 1, { 0xB7 } },
    { 0x36, 1, { 0x48 } },    /* Memory Access Control (新序列; 原为 0xA8) */
    { 0x3A, 1, { 0x55 } },
    { 0xB1, 2, { 0x00, 0x1A } },
    { 0xB6, 2, { 0x0A, 0xA2 } },
    { 0xF2, 1, { 0x00 } },
    { 0x26, 1, { 0x01 } },
    { 0xE0, 15, { 0x0F, 0x2A, 0x28, 0x08, 0x0E, 0x08, 0x54, 0xA9, 0x43, 0x0A, 0x0F, 0x00, 0x00, 0x00, 0x00 } },
    { 0xE1, 15, { 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2B, 0x56, 0x3C, 0x05, 0x10, 0x0F, 0x3F, 0x3F, 0x0F } },
    { 0x2B, 4, { 0x00, 0x00, 0x01, 0x3F } },
    { 0x2A, 4, { 0x00, 0x00, 0x00, 0xEF } },
};

static void atom_ili9341_init(esp_lcd_panel_io_handle_t io)
{
    for (size_t i = 0; i < sizeof(s_ili9341_init_cmds) / sizeof(s_ili9341_init_cmds[0]); i++) {
        const ili9341_init_cmd_t *c = &s_ili9341_init_cmds[i];
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, c->cmd, c->params, c->param_len));
    }
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, 0x11, NULL, 0));
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, 0x29, NULL, 0));
}

// -----------------------------------------------------------------------------
// 对外初始化入口
// -----------------------------------------------------------------------------

void lcd_init(void)
{
    // 背光先置低，稍后用 PWM 拉到 100%
    gpio_set_direction(LCD_PIN_BL, GPIO_MODE_OUTPUT);
    gpio_set_level(LCD_PIN_BL, 0);
    gpio_set_direction(LCD_PIN_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(LCD_PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(LCD_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(200));

    // 8080 总线
    esp_lcd_i80_bus_handle_t i80_bus = NULL;
    esp_lcd_i80_bus_config_t bus_config = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .dc_gpio_num = LCD_PIN_DC,
        .wr_gpio_num = LCD_PIN_PCLK,
        .data_gpio_nums = {
            LCD_PIN_D0, LCD_PIN_D1, LCD_PIN_D2, LCD_PIN_D3,
            LCD_PIN_D4, LCD_PIN_D5, LCD_PIN_D6, LCD_PIN_D7
        },
        .bus_width = 8,
        .max_transfer_bytes = 320 * 240 * sizeof(uint16_t) + 4096,
    };
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&bus_config, &i80_bus));

    gpio_set_drive_capability(LCD_PIN_D5, GPIO_DRIVE_CAP_3);
    gpio_set_drive_capability(LCD_PIN_PCLK, GPIO_DRIVE_CAP_3);

    // Panel IO
    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_i80_config_t io_config = {
        .cs_gpio_num = LCD_PIN_CS,
        .pclk_hz = 10 * 1000 * 1000,
        .trans_queue_depth = 10,
        .dc_levels = {0, 0, 0, 1},
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(i80_bus, &io_config, &io_handle));

    // Panel 设备
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(io_handle, &panel_config, &panel_handle));

    esp_lcd_panel_reset(panel_handle);
    esp_lcd_panel_init(panel_handle);
    atom_ili9341_init(io_handle);

    esp_lcd_panel_swap_xy(panel_handle, true);
    esp_lcd_panel_mirror(panel_handle, false, true);

    LCD_Fill(0, 0, 319, 239, LCD_BLACK);
    gpio_set_direction(LCD_PIN_BL, GPIO_MODE_OUTPUT);
    gpio_set_level(LCD_PIN_BL, 1);
}
