/*
 * UI 模块：界面绘制与布局
 * 仅依赖 lcd.h、touch.h（页面状态），不依赖传感器/任务逻辑。
 * 主任务负责状态与刷新时机，本模块只负责“画什么”。
 */

#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "touch.h"   /* page_state_t */

/** 显示 “Syncing Time...” 提示（启动时调用一次） */
void ui_show_syncing_time(void);

/**
 * 整屏刷新背景：清黑屏，若非首页则绘制底部 BACK 区域。
 * 切页或 force_refresh 时由主任务调用。
 */
void ui_refresh_background(page_state_t page);

/** 绘制首页：时间日期 + 三个入口按钮，home_cursor 为高亮项 0/1/2 */
void ui_draw_page_home(const struct tm *timeinfo, int8_t home_cursor);

/** 绘制温湿度页 */
void ui_draw_page_temp(float temp_c, float humi_percent);

/** 绘制气压与海拔页（pressure_hpa 单位 hPa，alt_m 单位 m） */
void ui_draw_page_press(float pressure_hpa, float alt_m);

/** 绘制光照页（数值 + 条形图） */
void ui_draw_page_light(uint16_t lux);

/** 绘制合并传感器页：温湿度 + 气压海拔 + 光照 一屏 */
void ui_draw_page_sensors(float temp_c, float humi_percent, float pressure_hpa, float alt_m, uint16_t lux);

/** 水平仪圆心与半径，main 计算气泡时用于限制在内圆内 */
#define LEVEL_CX           160
#define LEVEL_CY           120
#define LEVEL_INNER_R      90
#define LEVEL_BUBBLE_R     8
/** 绘制水平仪页：双圆 + 气泡 (bubble_x, bubble_y)；zero_countdown_sec>=0 时显示调节零点倒计时；angle_y/angle_z 为 Y/Z 轴倾斜角（度）用于实时显示 */
void ui_draw_page_level(int bubble_x, int bubble_y, int zero_countdown_sec, float angle_y, float angle_z);

/** 绘制体感小游戏页：三个入口 接水果/打砖块/太空飞船，tilt_cursor 为高亮项 0/1/2；full_redraw 为 true 时整页绘制，为 false 时仅重绘三个选项行（局部刷新） */
void ui_draw_page_game_tilt(int8_t tilt_cursor, bool full_redraw);

/** 绘制第二屏首页：时间日期 + 消息/游戏/设置 三选项，home2_cursor 为高亮项 0/1/2 */
void ui_draw_page_home2(const struct tm *timeinfo, int8_t home2_cursor);

/** 绘制消息子页框架（标题栏）；列表由 ui_draw_msg_list 绘制 */
void ui_draw_page_image(void);

/** AI 回答页（照搬消息页布局）：框架、列表、详情、按键 */
void ui_draw_page_ai_answer(void);
void ui_draw_ai_list(int scroll_offset, int selected_index);
void ui_ai_page_handle_key(int key_code, int *scroll_offset, int *selected_index);
void ui_draw_ai_detail(int selected_index);

/** 一页显示的消息条数 */
#define UI_MSG_PAGE_LINES  5
/** 绘制消息列表（scroll_offset=起始索引，selected_index=当前选中，0=最新） */
void ui_draw_msg_list(int scroll_offset, int selected_index);
/** 消息页按键：key_code 见 UI_MSG_KEY_*，scroll/selected 为输入输出 */
void ui_msg_page_handle_key(int key_code, int *scroll_offset, int *selected_index);
#define UI_MSG_KEY_UP    1
#define UI_MSG_KEY_DOWN  2
#define UI_MSG_KEY_ENTER 3
/** 进入详情（由 main 根据详情状态调用 ui_draw_msg_detail 绘制） */
void ui_msg_page_enter_detail(int selected_index);
/** 绘制单条消息详情（标题 + 时间 + 正文多行 + ENTER 返回提示） */
void ui_draw_msg_detail(int selected_index);

/** 绘制设置页：息屏时间 + 亮度 两项 */
void ui_draw_page_settings(uint8_t bl_percent, uint32_t sleep_timeout_ms, int8_t settings_cursor);

/** 绘制游戏菜单页：三个英文选项，对应 Bird / Snake / Tetris，game_cursor 为高亮项 0/1/2 */
void ui_draw_page_game_menu(int8_t game_cursor);

#endif /* UI_H */
