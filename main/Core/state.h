/*
 * state.h
 * 主逻辑、按键、触摸等多任务共享的 UI 状态。
 * 定义集中放在 state.c，本头文件仅做 extern 声明。
 */

#ifndef STATE_H
#define STATE_H

#include <stdint.h>
#include <stdbool.h>
#include "touch.h"   /* page_state_t */

/* ------------------------- 页面与光标 ------------------------- */
extern volatile page_state_t current_page;
extern volatile int8_t home_cursor;
extern volatile int8_t home2_cursor;
extern volatile int8_t game_cursor;
extern volatile int8_t home_index;
extern volatile int8_t tilt_cursor;

/* ------------------------- 按键事件（button_task 写，main_logic 消费） ------------------------- */
extern volatile bool btn_left_pressed;
extern volatile bool btn_left_long_pressed;
extern volatile bool btn_mid_pressed;
extern volatile bool btn_mid_long_pressed;
extern volatile bool btn_right_pressed;
extern volatile bool btn_right_long_pressed;

/* ------------------------- 息屏/唤醒（按键与触摸写，main_logic 读并清零） ------------------------- */
extern volatile bool g_user_activity_flag;
extern volatile bool g_screen_off;

#endif /* STATE_H */
