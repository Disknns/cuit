/*
 * main_logic.c
 * 主逻辑任务：传感器读取、息屏/唤醒、按键分派、页面切换、UI 调度与背光。
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "state.h"
#include "sensor.h"
#include "ui.h"
#include "lcd.h"
#include "msg_store.h"
#include "ai_answer_store.h"
#include "game.h"
#include "audio.h"

static const char *TAG = "SMART_MONITOR";

#define SCREEN_OFF_TIMEOUT_MS  (60 * 1000)

void main_logic_task(void *pvParameters)
{
    vTaskDelay(pdMS_TO_TICKS(1000));
    sensor_init();

    time_t now;
    struct tm timeinfo;
    bool force_refresh = true;
    page_state_t last_page = PAGE_HOME;
    uint8_t backlight_percent = 100;
    static float current_bl = 100.0f;
    static uint8_t last_sent_bl = 100;

    ui_show_syncing_time();

    while (1) {
        sensor_read();

        float t = g_sensor_data.temp;
        float h = g_sensor_data.humi;
        float p = g_sensor_data.press;
        float alt = g_sensor_data.alt;
        uint16_t lux = g_sensor_data.lux;

        static uint32_t s_last_activity_ms = 0;
        static bool s_screen_off = false;
        static uint8_t s_bl_before_off = 100;
        static uint32_t s_screen_off_timeout_ms = SCREEN_OFF_TIMEOUT_MS;
        static uint8_t  s_sleep_idx = 1;
        static uint8_t  s_bl_idx = 4;
        static int8_t   s_settings_cursor = 0;
        static int      s_msg_scroll_offset = 0;
        static int      s_msg_selected_index = 0;
        static bool     s_msg_in_detail = false;
        static int      s_ai_scroll_offset = 0;
        static int      s_ai_selected_index = 0;
        static bool     s_ai_in_detail = false;
        static int      s_last_ai_detail_drawn = -1;
        static uint32_t level_zero_countdown_ms = 0;
        static uint32_t level_countdown_start_ms = 0;
        static float    level_ref_ay = 0.0f;
        static float    level_ref_az = 0.0f;
        static float    level_filtered_ay = 0.0f;
        static float    level_filtered_az = 0.0f;
        static float    level_angle_y = 0.0f;
        static float    level_angle_z = 0.0f;
        static float    s_prev_ax = 0.0f, s_prev_ay = 0.0f, s_prev_az = 0.0f;
        static bool     s_accel_valid = false;
        const uint32_t sleep_presets_ms[] = {30 * 1000, 60 * 1000, 120 * 1000, 300 * 1000};
        const uint8_t  bl_presets[] = {20, 40, 60, 80, 100};

        uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        if (s_last_activity_ms == 0) s_last_activity_ms = now_ms;

        /* 抬手亮屏：xyz 任一方在相邻采样间剧烈变化则视为抬手，置位活动标志 */
#define RAISE_ACCEL_THRESHOLD_G  0.4f
        {
            float ax = g_sensor_data.accel_x;
            float ay = g_sensor_data.accel_y;
            float az = g_sensor_data.accel_z;
            if (s_accel_valid) {
                float dax = fabsf(ax - s_prev_ax);
                float day = fabsf(ay - s_prev_ay);
                float daz = fabsf(az - s_prev_az);
                if (dax >= RAISE_ACCEL_THRESHOLD_G || day >= RAISE_ACCEL_THRESHOLD_G || daz >= RAISE_ACCEL_THRESHOLD_G) {
                    g_user_activity_flag = true;
                }
            }
            s_prev_ax = ax;
            s_prev_ay = ay;
            s_prev_az = az;
            s_accel_valid = true;
        }
#undef RAISE_ACCEL_THRESHOLD_G

        bool has_activity = g_user_activity_flag;
        if (has_activity) {
            g_user_activity_flag = false;
            s_last_activity_ms = now_ms;
        }
        if (current_page == PAGE_GAME_BIRD) {
            s_last_activity_ms = now_ms;
        }

        if (s_screen_off) {
            g_screen_off = true;
            if (has_activity) {
                s_screen_off = false;
                g_screen_off = false;
                if (s_bl_before_off == 0) s_bl_before_off = backlight_percent;
                lcd_set_backlight_percent(s_bl_before_off);
                current_bl = (float)s_bl_before_off;
                last_sent_bl = s_bl_before_off;
                force_refresh = true;
            }
            btn_left_pressed = false;
            btn_left_long_pressed = false;
            btn_mid_pressed = false;
            btn_mid_long_pressed = false;
            btn_right_pressed = false;
            btn_right_long_pressed = false;
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        } else {
            g_screen_off = false;
            if ((now_ms - s_last_activity_ms) >= s_screen_off_timeout_ms) {
                s_screen_off = true;
                g_screen_off = true;
                s_bl_before_off = last_sent_bl;
                lcd_set_backlight_percent(0);
                current_bl = 0.0f;
                last_sent_bl = 0;
                vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }
        }

        /* 左键 */
        if (btn_left_pressed || btn_left_long_pressed) {
            (void)btn_left_long_pressed;
            audio_play_click();
            btn_left_pressed = false;
            btn_left_long_pressed = false;

            if (current_page == PAGE_IMAGE) {
                current_page = PAGE_HOME2;
                s_msg_in_detail = false;
                force_refresh = true;
            } else if (current_page == PAGE_AI_ANSWER) {
                current_page = PAGE_HOME;
                s_ai_in_detail = false;
                force_refresh = true;
            } else if (current_page == PAGE_HOME || current_page == PAGE_HOME2) {
                page_state_t prev_page = current_page;
                home_index = (home_index + 5) % 6;
                if (home_index <= 2) {
                    current_page = PAGE_HOME;
                    home_cursor = home_index;
                } else {
                    current_page = PAGE_HOME2;
                    home2_cursor = home_index - 3;
                }
                if (current_page != prev_page) force_refresh = true;
            } else if (current_page == PAGE_SETTINGS) {
                current_page = PAGE_HOME2;
                force_refresh = true;
            } else if (current_page == PAGE_GAME_MENU) {
                current_page = PAGE_HOME2;
                force_refresh = true;
            } else if (current_page == PAGE_SENSORS || current_page == PAGE_LEVEL) {
                current_page = PAGE_HOME;
                home_index = home_cursor;
                force_refresh = true;
            } else if (current_page == PAGE_GAME_BIRD) {
                if (g_current_game_type == GAME_TYPE_SNAKE) {
                    g_snake_turn_left_requested = true;
                } else if (g_current_game_type == GAME_TYPE_TETRIS) {
                    g_tetris_move_left_requested = true;
                }
            }
        }

        /* 中键 */
        if (btn_mid_pressed || btn_mid_long_pressed) {
            bool was_long = btn_mid_long_pressed;
            audio_play_click();
            btn_mid_pressed = false;
            btn_mid_long_pressed = false;

            if (current_page == PAGE_HOME) {
                home_index = home_cursor;
                if (home_cursor == 0) current_page = PAGE_SENSORS;
                else if (home_cursor == 1) {
                    current_page = PAGE_LEVEL;
                    level_zero_countdown_ms = 3000;
                    level_countdown_start_ms = now_ms;
                    level_filtered_ay = 0.0f;
                    level_filtered_az = 0.0f;
                } else if (home_cursor == 2) {
                    current_page = PAGE_AI_ANSWER;
                    s_ai_selected_index = 0;
                    s_ai_scroll_offset = 0;
                    s_ai_in_detail = false;
                }
                force_refresh = true;
            } else if (current_page == PAGE_SENSORS || current_page == PAGE_LEVEL) {
                current_page = PAGE_HOME;
                home_index = home_cursor;
                force_refresh = true;
            } else if (current_page == PAGE_AI_ANSWER) {
                if (s_ai_in_detail) {
                    if (was_long) {
                        if (ai_answer_store_remove(s_ai_selected_index)) {
                            s_ai_in_detail = false;
                            s_ai_selected_index = 0;
                            s_ai_scroll_offset = 0;
                            force_refresh = true;
                        }
                    } else {
                        s_ai_in_detail = false;
                        force_refresh = true;
                    }
                } else {
                    if (!was_long) {
                        int cnt = ai_answer_store_get_count();
                        if (cnt > 0) {
                            s_ai_in_detail = true;
                            force_refresh = true;
                        }
                    }
                }
            } else if (current_page == PAGE_HOME2) {
                home_index = 3 + home2_cursor;
                if (home2_cursor == 0) current_page = PAGE_IMAGE;
                else if (home2_cursor == 1) {
                    current_page = PAGE_GAME_MENU;
                    game_cursor = 0;
                } else if (home2_cursor == 2) current_page = PAGE_SETTINGS;
                force_refresh = true;
            } else if (current_page == PAGE_IMAGE) {
                if (s_msg_in_detail) {
                    if (was_long) {
                        if (msg_store_remove(s_msg_selected_index)) {
                            s_msg_in_detail = false;
                            s_msg_selected_index = 0;
                            s_msg_scroll_offset  = 0;
                            force_refresh = true;
                        }
                    } else {
                        s_msg_in_detail = false;
                        force_refresh = true;
                    }
                } else {
                    if (!was_long) {
                        s_msg_in_detail = true;
                        force_refresh = true;
                    }
                }
            } else if (current_page == PAGE_SETTINGS) {
                if (s_settings_cursor == 0) {
                    s_sleep_idx = (s_sleep_idx + 1) % (sizeof(sleep_presets_ms) / sizeof(sleep_presets_ms[0]));
                    s_screen_off_timeout_ms = sleep_presets_ms[s_sleep_idx];
                } else {
                    s_bl_idx = (s_bl_idx + 1) % (sizeof(bl_presets) / sizeof(bl_presets[0]));
                    backlight_percent = bl_presets[s_bl_idx];
                    lcd_set_backlight_percent(backlight_percent);
                    current_bl = (float)backlight_percent;
                    last_sent_bl = backlight_percent;
                }
                force_refresh = true;
            } else if (current_page == PAGE_GAME_MENU) {
                if (game_cursor == 0) {
                    if (game_start_flappy_bird() == ESP_OK) {
                        current_page = PAGE_GAME_BIRD;
                        force_refresh = true;
                    } else ESP_LOGW(TAG, "Failed to start Flappy Bird");
                } else if (game_cursor == 1) {
                    if (game_start_snake() == ESP_OK) {
                        current_page = PAGE_GAME_BIRD;
                        force_refresh = true;
                    } else ESP_LOGW(TAG, "Failed to start Snake");
                } else if (game_cursor == 2) {
                    if (game_start_tetris() == ESP_OK) {
                        current_page = PAGE_GAME_BIRD;
                        force_refresh = true;
                    } else ESP_LOGW(TAG, "Failed to start Tetris");
                } else if (game_cursor == 3) {
                    if (game_start_catch_fruit() == ESP_OK) {
                        current_page = PAGE_GAME_BIRD;
                        force_refresh = true;
                    } else ESP_LOGW(TAG, "Failed to start Catch Fruit");
                } else if (game_cursor == 4) {
                    if (game_start_breakout() == ESP_OK) {
                        current_page = PAGE_GAME_BIRD;
                        force_refresh = true;
                    } else ESP_LOGW(TAG, "Failed to start Breakout");
                } else if (game_cursor == 5) {
                    if (game_start_spaceship() == ESP_OK) {
                        current_page = PAGE_GAME_BIRD;
                        force_refresh = true;
                    } else ESP_LOGW(TAG, "Failed to start Spaceship");
                }
            } else if (current_page == PAGE_GAME_BIRD) {
                if (was_long) {
                    g_game_exit_requested = true;
                } else {
                    if (g_current_game_type == GAME_TYPE_BIRD) {
                        g_game_flap_requested = true;
                    } else if (g_current_game_type == GAME_TYPE_TETRIS) {
                        g_tetris_rotate_cw_requested = true;
                    }
                }
            }
        }

        /* 右键 */
        if (btn_right_pressed || btn_right_long_pressed) {
            bool was_long = btn_right_long_pressed;
            audio_play_click();
            btn_right_pressed = false;
            btn_right_long_pressed = false;

            if (current_page == PAGE_IMAGE) {
                if (!s_msg_in_detail) {
                    ui_msg_page_handle_key(was_long ? UI_MSG_KEY_UP : UI_MSG_KEY_DOWN,
                                           &s_msg_scroll_offset, &s_msg_selected_index);
                    force_refresh = true;
                }
            } else if (current_page == PAGE_HOME || current_page == PAGE_HOME2) {
                page_state_t prev_page = current_page;
                home_index = (home_index + 1) % 6;
                if (home_index <= 2) {
                    current_page = PAGE_HOME;
                    home_cursor = home_index;
                } else {
                    current_page = PAGE_HOME2;
                    home2_cursor = home_index - 3;
                }
                if (current_page != prev_page) force_refresh = true;
            } else if (current_page == PAGE_SETTINGS) {
                s_settings_cursor = (s_settings_cursor + 1) % 2;
                force_refresh = true;
            } else if (current_page == PAGE_GAME_MENU) {
                game_cursor = (game_cursor + 1) % 6;
            } else if (current_page == PAGE_AI_ANSWER) {
                if (!s_ai_in_detail) {
                    ui_ai_page_handle_key(was_long ? UI_MSG_KEY_UP : UI_MSG_KEY_DOWN,
                                          &s_ai_scroll_offset, &s_ai_selected_index);
                    force_refresh = true;
                }
            } else if (current_page == PAGE_SENSORS || current_page == PAGE_LEVEL) {
                current_page = PAGE_HOME;
                home_index = home_cursor;
                force_refresh = true;
            } else if (current_page == PAGE_GAME_BIRD) {
                if (g_current_game_type == GAME_TYPE_SNAKE) {
                    g_snake_turn_right_requested = true;
                } else if (g_current_game_type == GAME_TYPE_TETRIS) {
                    g_tetris_move_right_requested = true;
                }
            }
        }

        if (current_page != last_page) {
            force_refresh = true;
            if (current_page == PAGE_IMAGE) {
                s_msg_selected_index = 0;
                s_msg_scroll_offset  = 0;
                s_msg_in_detail      = false;
            }
            if (current_page == PAGE_AI_ANSWER) {
                s_ai_selected_index = 0;
                s_ai_scroll_offset  = 0;
                s_ai_in_detail      = false;
            }
            last_page = current_page;
        }

        if (current_page == PAGE_LEVEL) force_refresh = true;
        if (force_refresh) {
            ui_refresh_background(current_page);
            force_refresh = false;
        }

        if (current_page == PAGE_AI_ANSWER && !s_ai_in_detail && ai_answer_store_get_and_clear_refresh_flag()) {
            ui_draw_ai_list(s_ai_scroll_offset, s_ai_selected_index);
        }

        if (current_page == PAGE_LEVEL && level_zero_countdown_ms > 0) {
            uint32_t elapsed = now_ms - level_countdown_start_ms;
            if (elapsed >= 3000) {
                level_zero_countdown_ms = 0;
                level_ref_ay = g_sensor_data.accel_y;
                level_ref_az = g_sensor_data.accel_z;
            } else {
                level_zero_countdown_ms = 3000 - elapsed;
            }
        }

        if (current_page == PAGE_IMAGE && !s_msg_in_detail && msg_store_get_and_clear_refresh_flag()) {
            ui_draw_msg_list(s_msg_scroll_offset, s_msg_selected_index);
        }

        time(&now);
        localtime_r(&now, &timeinfo);

        switch (current_page) {
            case PAGE_HOME:
                ui_draw_page_home(&timeinfo, home_cursor);
                break;
            case PAGE_SENSORS:
                ui_draw_page_sensors(t, h, p / 100.0f, alt, lux);
                break;
            case PAGE_LEVEL: {
                int lb_x, lb_y, countdown_sec;
                if (level_zero_countdown_ms > 0) {
                    lb_x = LEVEL_CX;
                    lb_y = LEVEL_CY;
                    countdown_sec = (int)((level_zero_countdown_ms + 999) / 1000);
                } else {
                    float offset_ay = g_sensor_data.accel_y - level_ref_ay;
                    float offset_az = g_sensor_data.accel_z - level_ref_az;
                    float diff_y = fabsf(offset_ay - level_filtered_ay);
                    float alpha_y = 0.05f + diff_y * 2.0f;
                    if (alpha_y > 0.6f) alpha_y = 0.6f;
                    level_filtered_ay = (1.0f - alpha_y) * level_filtered_ay + alpha_y * offset_ay;
                    float diff_z = fabsf(offset_az - level_filtered_az);
                    float alpha_z = 0.05f + diff_z * 2.0f;
                    if (alpha_z > 0.6f) alpha_z = 0.6f;
                    level_filtered_az = (1.0f - alpha_z) * level_filtered_az + alpha_z * offset_az;
                    const float scale = 60.0f;
                    float dx = scale * level_filtered_ay;
                    float dy = -scale * level_filtered_az;
                    const int max_off = LEVEL_INNER_R - LEVEL_BUBBLE_R;
                    float d2 = dx * dx + dy * dy;
                    if (d2 > (float)(max_off * max_off) && d2 > 0.01f) {
                        float s = (float)max_off / (float)sqrtf(d2);
                        dx *= s;
                        dy *= s;
                    }
                    lb_x = LEVEL_CX + (int)(dx + 0.5f);
                    lb_y = LEVEL_CY + (int)(dy + 0.5f);
                    countdown_sec = -1;
                    float clamp_ay = fminf(fmaxf(level_filtered_ay, -1.0f), 1.0f);
                    float clamp_az = fminf(fmaxf(level_filtered_az, -1.0f), 1.0f);
                    level_angle_y = asinf(clamp_ay) * (180.0f / 3.14159265f);
                    level_angle_z = asinf(clamp_az) * (180.0f / 3.14159265f);
                }
                ui_draw_page_level(lb_x, lb_y, countdown_sec, level_angle_y, level_angle_z);
                break;
            }
            case PAGE_AI_ANSWER:
                if (s_ai_in_detail) {
                    if (force_refresh || s_last_ai_detail_drawn != s_ai_selected_index) {
                        ui_draw_ai_detail(s_ai_selected_index);
                        s_last_ai_detail_drawn = s_ai_selected_index;
                    }
                } else {
                    s_last_ai_detail_drawn = -1;
                    ui_draw_page_ai_answer();
                    ui_draw_ai_list(s_ai_scroll_offset, s_ai_selected_index);
                }
                break;
            case PAGE_HOME2:
                ui_draw_page_home2(&timeinfo, home2_cursor);
                break;
            case PAGE_IMAGE:
                if (s_msg_in_detail) {
                    ui_draw_msg_detail(s_msg_selected_index);
                } else {
                    ui_draw_page_image();
                    ui_draw_msg_list(s_msg_scroll_offset, s_msg_selected_index);
                }
                break;
            case PAGE_SETTINGS:
                ui_draw_page_settings(backlight_percent, s_screen_off_timeout_ms, s_settings_cursor);
                break;
            case PAGE_GAME_MENU:
                ui_draw_page_game_menu(game_cursor);
                break;
            case PAGE_GAME_TILT:
                /* 体感已并入游戏菜单第二页，此处不应到达 */
                break;
            case PAGE_GAME_BIRD:
                break;
        }

        {
            float factor = 1.0f;
            if (lux < 10)       factor = 1.0f;
            else if (lux < 50)  factor = 0.8f;
            else if (lux < 200) factor = 0.6f;
            else if (lux < 500) factor = 0.4f;
            else                factor = 0.2f;
            float target = backlight_percent * factor;
            if (target < 5.0f) target = 5.0f;
            if (target > 100.0f) target = 100.0f;
            current_bl = current_bl * 0.8f + target * 0.2f;
            uint8_t send_bl = (uint8_t)(current_bl + 0.5f);
            if (send_bl != last_sent_bl) {
                lcd_set_backlight_percent(send_bl);
                last_sent_bl = send_bl;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
