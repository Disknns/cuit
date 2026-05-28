/*
 * state.c
 * 多任务共享的 UI 状态定义。
 */

#include "state.h"

volatile page_state_t current_page = PAGE_HOME;
volatile int8_t home_cursor = 0;
volatile int8_t home2_cursor = 0;
volatile int8_t game_cursor = 0;
volatile int8_t home_index = 0;
volatile int8_t tilt_cursor = 0;

volatile bool btn_left_pressed = false;
volatile bool btn_left_long_pressed = false;
volatile bool btn_mid_pressed = false;
volatile bool btn_mid_long_pressed = false;
volatile bool btn_right_pressed = false;
volatile bool btn_right_long_pressed = false;

volatile bool g_user_activity_flag = false;
volatile bool g_screen_off = false;
