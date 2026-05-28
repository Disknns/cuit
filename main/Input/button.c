/*
 * button.c
 * 三键扫描：消抖 + 长按检测，置位 state 中的标志供 main_logic 消费。
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "state.h"

/* 物理按键 GPIO：低电平有效，需上拉。左(46) / 中(2) / 右(45) */
#define BTN_LEFT   46
#define BTN_MID    2
#define BTN_RIGHT  45

#define LONG_PRESS_MS  300
#define DEBOUNCE_MS   20
#define POLL_MS       10

void button_task(void *arg)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BTN_LEFT) | (1ULL << BTN_MID) | (1ULL << BTN_RIGHT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = 1,
        .pull_down_en = 0,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);

    while (1) {
        /* 左键 */
        if (gpio_get_level(BTN_LEFT) == 0) {
            vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));
            if (gpio_get_level(BTN_LEFT) == 0) {
                g_user_activity_flag = true;
                bool suppress = g_screen_off;
                TickType_t start = xTaskGetTickCount();
                bool long_press = false;
                while (gpio_get_level(BTN_LEFT) == 0) {
                    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
                    if ((xTaskGetTickCount() - start) * portTICK_PERIOD_MS >= LONG_PRESS_MS)
                        long_press = true;
                }
                if (!suppress) {
                    if (long_press) btn_left_long_pressed = true;
                    else           btn_left_pressed = true;
                }
            }
        }

        /* 中键 */
        if (gpio_get_level(BTN_MID) == 0) {
            vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));
            if (gpio_get_level(BTN_MID) == 0) {
                g_user_activity_flag = true;
                bool suppress = g_screen_off;
                TickType_t start = xTaskGetTickCount();
                bool long_press = false;
                while (gpio_get_level(BTN_MID) == 0) {
                    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
                    if ((xTaskGetTickCount() - start) * portTICK_PERIOD_MS >= LONG_PRESS_MS)
                        long_press = true;
                }
                if (!suppress) {
                    if (long_press) btn_mid_long_pressed = true;
                    else           btn_mid_pressed = true;
                }
            }
        }

        /* 右键 */
        if (gpio_get_level(BTN_RIGHT) == 0) {
            vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));
            if (gpio_get_level(BTN_RIGHT) == 0) {
                g_user_activity_flag = true;
                bool suppress = g_screen_off;
                TickType_t start = xTaskGetTickCount();
                bool long_press = false;
                while (gpio_get_level(BTN_RIGHT) == 0) {
                    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
                    if ((xTaskGetTickCount() - start) * portTICK_PERIOD_MS >= LONG_PRESS_MS)
                        long_press = true;
                }
                if (!suppress) {
                    if (long_press) btn_right_long_pressed = true;
                    else           btn_right_pressed = true;
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
