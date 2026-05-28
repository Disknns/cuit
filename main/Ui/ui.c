/*
 * UI 模块实现：各页面绘制（含消息页列表与按键），仅调用 lcd 与 msg_store 接口
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "ui.h"
#include "lcd.h"
#include "font_driver.h"  /* 消息界面用 LCD_ShowString_Mixed 显示 UTF-8 汉字 */
#include "msg_store.h"
#include "ai_answer_store.h"

/* 左上角未读消息角标：仅主页/第二屏显示，无未读时不画并清空该区域 */
#define UNREAD_BADGE_X0    0
#define UNREAD_BADGE_Y0    0
#define UNREAD_BADGE_W     100
#define UNREAD_BADGE_H     20

void ui_draw_unread_badge(void)
{
    int n = msg_store_get_unread_count();
    LCD_Fill(UNREAD_BADGE_X0, UNREAD_BADGE_Y0, UNREAD_BADGE_X0 + UNREAD_BADGE_W - 1, UNREAD_BADGE_Y0 + UNREAD_BADGE_H - 1, BLACK);
    if (n <= 0) {
        return;
    }
    uint16_t x = UNREAD_BADGE_X0 + 2;
    uint16_t y = UNREAD_BADGE_Y0 + 2;
    LCD_ShowChinese(x, y, "未", RED, BLACK);  x += 16;
    LCD_ShowChinese(x, y, "读", RED, BLACK);  x += 16;
    LCD_ShowChinese(x, y, "消", RED, BLACK);  x += 16;
    LCD_ShowChinese(x, y, "息", RED, BLACK);  x += 16;
    LCD_ShowChar(x, y, ':', 12, RED, BLACK);  x += 6;
    if (n >= 10) {
        LCD_ShowChar(x, y, (char)('0' + n / 10), 12, RED, BLACK);
        x += 6;
    }
    LCD_ShowChar(x, y, (char)('0' + n % 10), 12, RED, BLACK);
}

void ui_show_syncing_time(void)
{
    LCD_ShowString(80, 120, "Syncing Time...", 16, RED, BLACK);
}

void ui_refresh_background(page_state_t page)
{
    LCD_Fill(0, 0, 319, 239, BLACK);
    /* 第一屏、第二屏首页、水平仪全屏圆、游戏运行页不画 BACK 条。 */
    if (page != PAGE_HOME && page != PAGE_HOME2 && page != PAGE_GAME_BIRD && page != PAGE_LEVEL) {
        LCD_Fill(0, BACK_BTN_Y_START, 319, BACK_BTN_Y_END, RED);
        LCD_ShowString(120, BACK_BTN_Y_START + 12, "BACK", 16, BLACK, RED);
    }
}

void ui_draw_page_home(const struct tm *timeinfo, int8_t home_cursor)
{
    char buf[32];

    ui_draw_unread_badge();

    if (timeinfo && timeinfo->tm_year > 120) {
        /* 显示到秒：HH:MM:SS */
        strftime(buf, sizeof(buf), "%H:%M:%S", timeinfo);
        LCD_Fill(100, 5, 240, 29, BLACK);
        LCD_ShowString(100, 5, buf, 24, RED, BLACK);

        strftime(buf, sizeof(buf), "%Y-%m-%d", timeinfo);
        LCD_Fill(100, 35, 240, 51, BLACK);
        LCD_ShowString(100, 35, buf, 16, RED, BLACK);
    }

    uint16_t fg, bg;

    bg = (home_cursor == 0) ? RED : BLACK;
    fg = (home_cursor == 0) ? BLACK : RED;
    LCD_Fill(20, BTN1_Y_START, 300, BTN1_Y_END, bg);
    LCD_ShowString(60, BTN1_Y_START + 14, "1.", 16, fg, bg);
    LCD_ShowChinese(80, BTN1_Y_START + 14, "传", fg, bg);
    LCD_ShowChinese(96, BTN1_Y_START + 14, "感", fg, bg);
    LCD_ShowChinese(112, BTN1_Y_START + 14, "器", fg, bg);

    bg = (home_cursor == 1) ? RED : BLACK;
    fg = (home_cursor == 1) ? BLACK : RED;
    LCD_Fill(20, BTN2_Y_START, 300, BTN2_Y_END, bg);
    LCD_ShowString(60, BTN2_Y_START + 14, "2.", 16, fg, bg);
    LCD_ShowChinese(80, BTN2_Y_START + 14, "水", fg, bg);
    LCD_ShowChinese(96, BTN2_Y_START + 14, "平", fg, bg);
    LCD_ShowChinese(112, BTN2_Y_START + 14, "仪", fg, bg);

    bg = (home_cursor == 2) ? RED : BLACK;
    fg = (home_cursor == 2) ? BLACK : RED;
    LCD_Fill(20, BTN3_Y_START, 300, BTN3_Y_END, bg);
    LCD_ShowString(60, BTN3_Y_START + 14, "3.AI", 16, fg, bg);
    LCD_ShowChinese(100, BTN3_Y_START + 14, "回", fg, bg);
    LCD_ShowChinese(116, BTN3_Y_START + 14, "答", fg, bg);
}

void ui_draw_page_temp(float temp_c, float humi_percent)
{
    char buf[32];

    LCD_ShowChinese(80, 20, "温", RED, BLACK);
    LCD_ShowChinese(96, 20, "湿", RED, BLACK);
    LCD_ShowChinese(112, 20, "度", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);

    LCD_ShowChinese(40, 80, "温", RED, BLACK);
    LCD_ShowChinese(56, 80, "度", RED, BLACK);
    LCD_ShowString(72, 80, ":", 16, RED, BLACK);
    snprintf(buf, sizeof(buf), "%.1f C", temp_c);
    LCD_ShowString(88, 80, buf, 24, RED, BLACK);

    LCD_ShowChinese(40, 120, "湿", RED, BLACK);
    LCD_ShowChinese(56, 120, "度", RED, BLACK);
    LCD_ShowString(72, 120, ":", 16, RED, BLACK);
    snprintf(buf, sizeof(buf), "%.1f %%", humi_percent);
    LCD_ShowString(88, 120, buf, 24, RED, BLACK);
}

void ui_draw_page_press(float pressure_hpa, float alt_m)
{
    char buf[32];

    LCD_ShowChinese(80, 20, "气", RED, BLACK);
    LCD_ShowChinese(96, 20, "压", RED, BLACK);
    LCD_ShowChinese(112, 20, "海", RED, BLACK);
    LCD_ShowChinese(128, 20, "拔", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);

    LCD_ShowChinese(40, 90, "气", RED, BLACK);
    LCD_ShowChinese(56, 90, "压", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %.0f hPa", pressure_hpa);
    LCD_ShowString(72, 90, buf, 16, RED, BLACK);

    LCD_ShowChinese(40, 130, "海", RED, BLACK);
    LCD_ShowChinese(56, 130, "拔", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %.1f m", alt_m);
    LCD_ShowString(72, 130, buf, 16, RED, BLACK);
}

void ui_draw_page_light(uint16_t lux)
{
    char buf[32];
    uint16_t bar_len = (lux > 1000) ? 200 : (lux / 5);

    LCD_ShowChinese(80, 20, "光", RED, BLACK);
    LCD_ShowChinese(96, 20, "照", RED, BLACK);
    LCD_ShowChinese(112, 20, "强", RED, BLACK);
    LCD_ShowChinese(128, 20, "度", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);

    snprintf(buf, sizeof(buf), "%d Lx", lux);
    LCD_ShowString(110, 100, buf, 24, RED, BLACK);

    LCD_Fill(60, 140, 260, 150, BLACK);
    if (bar_len > 0) {
        LCD_Fill(60, 140, 60 + bar_len, 150, RED);
    }
}

void ui_draw_page_sensors(float temp_c, float humi_percent, float pressure_hpa, float alt_m, uint16_t lux)
{
    char buf[32];
    uint16_t bar_len = (lux > 1000) ? 200 : (lux / 5);

    LCD_ShowChinese(60, 12, "传", RED, BLACK);
    LCD_ShowChinese(76, 12, "感", RED, BLACK);
    LCD_ShowChinese(92, 12, "器", RED, BLACK);
    LCD_Fill(0, 38, 319, 40, RED);

    /* 温湿度 */
    LCD_ShowChinese(20, 52, "温", RED, BLACK);
    LCD_ShowChinese(36, 52, "度", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %.1f C", temp_c);
    LCD_ShowString(52, 52, buf, 16, RED, BLACK);
    LCD_ShowChinese(20, 72, "湿", RED, BLACK);
    LCD_ShowChinese(36, 72, "度", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %.1f %%", humi_percent);
    LCD_ShowString(52, 72, buf, 16, RED, BLACK);

    /* 气压海拔 */
    LCD_ShowChinese(20, 96, "气", RED, BLACK);
    LCD_ShowChinese(36, 96, "压", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %.0f hPa", pressure_hpa);
    LCD_ShowString(52, 96, buf, 16, RED, BLACK);
    LCD_ShowChinese(20, 116, "海", RED, BLACK);
    LCD_ShowChinese(36, 116, "拔", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %.1f m", alt_m);
    LCD_ShowString(52, 116, buf, 16, RED, BLACK);

    /* 光照 */
    LCD_ShowChinese(20, 140, "光", RED, BLACK);
    LCD_ShowChinese(36, 140, "照", RED, BLACK);
    snprintf(buf, sizeof(buf), ": %d Lx", lux);
    LCD_ShowString(52, 140, buf, 16, RED, BLACK);
    LCD_Fill(20, 158, 220, 168, BLACK);
    if (bar_len > 0) {
        LCD_Fill(20, 158, 20 + bar_len, 168, RED);
    }
}

/* 水平仪：圆心/半径见 ui.h（LEVEL_CX/CY/INNER_R/BUBBLE_R），此处仅外圆半径 */
#define LEVEL_OUTER_R      115

static void draw_circle(uint16_t cx, uint16_t cy, uint16_t r, uint16_t color)
{
    for (int i = 0; i < 360; i++) {
        float rad = (float)i * 3.14159265f / 180.0f;
        int x = (int)(cx + r * cosf(rad) + 0.5f);
        int y = (int)(cy + r * sinf(rad) + 0.5f);
        if (x >= 0 && x <= 319 && y >= 0 && y <= 239) {
            LCD_DrawPoint((uint16_t)x, (uint16_t)y, color);
        }
    }
}

static void draw_fill_circle(uint16_t cx, uint16_t cy, uint16_t r, uint16_t color)
{
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) {
                int x = cx + dx;
                int y = cy + dy;
                if (x >= 0 && x <= 319 && y >= 0 && y <= 239) {
                    LCD_DrawPoint((uint16_t)x, (uint16_t)y, color);
                }
            }
        }
    }
}

/* 水平仪角度显示区域：左上角 Y 轴、右上角 X 轴，16 点阵约 8px/字高 16px */
#define LEVEL_ANGLE_LEFT_X    2
#define LEVEL_ANGLE_LEFT_Y    2
#define LEVEL_ANGLE_RIGHT_X   200
#define LEVEL_ANGLE_RIGHT_Y   2
#define LEVEL_ANGLE_BOX_W     118
#define LEVEL_ANGLE_BOX_H     18

void ui_draw_page_level(int bubble_x, int bubble_y, int zero_countdown_sec, float angle_y, float angle_z)
{
    draw_circle(LEVEL_CX, LEVEL_CY, LEVEL_OUTER_R, RED);
    draw_circle(LEVEL_CX, LEVEL_CY, LEVEL_INNER_R, RED);
    draw_fill_circle(bubble_x, bubble_y, LEVEL_BUBBLE_R, RED);
    if (zero_countdown_sec >= 0) {
        char buf[32];
        snprintf(buf, sizeof(buf), "Adjust zero: %d s", zero_countdown_sec);
        LCD_ShowString(70, 100, buf, 16, RED, BLACK);
    } else {
        /* 实时显示 Y/Z 轴倾斜角：先背景色覆盖旧数值再绘制，防花屏 */
        char buf[32];
        LCD_Fill(LEVEL_ANGLE_LEFT_X, LEVEL_ANGLE_LEFT_Y,
                 LEVEL_ANGLE_LEFT_X + LEVEL_ANGLE_BOX_W - 1, LEVEL_ANGLE_LEFT_Y + LEVEL_ANGLE_BOX_H - 1, BLACK);
        snprintf(buf, sizeof(buf), "Y: %.1f deg", (double)angle_y);
        LCD_ShowString(LEVEL_ANGLE_LEFT_X, LEVEL_ANGLE_LEFT_Y, buf, 16, RED, BLACK);

        LCD_Fill(LEVEL_ANGLE_RIGHT_X, LEVEL_ANGLE_RIGHT_Y,
                 LEVEL_ANGLE_RIGHT_X + LEVEL_ANGLE_BOX_W - 1, LEVEL_ANGLE_RIGHT_Y + LEVEL_ANGLE_BOX_H - 1, BLACK);
        snprintf(buf, sizeof(buf), "X: %.1f deg", (double)angle_z);
        LCD_ShowString(LEVEL_ANGLE_RIGHT_X, LEVEL_ANGLE_RIGHT_Y, buf, 16, RED, BLACK);
    }
}

void ui_draw_page_game_tilt(int8_t tilt_cursor, bool full_redraw)
{
    uint16_t fg, bg;

    if (full_redraw) {
        LCD_ShowChinese(60, 20, "体", RED, BLACK);
        LCD_ShowChinese(76, 20, "感", RED, BLACK);
        LCD_ShowChinese(92, 20, "小", RED, BLACK);
        LCD_ShowChinese(108, 20, "游", RED, BLACK);
        LCD_ShowChinese(124, 20, "戏", RED, BLACK);
        LCD_Fill(0, 50, 319, 52, RED);
    }

    /* 1. 接水果（局部刷新时也只重绘三行） */
    bg = (tilt_cursor == 0) ? RED : BLACK;
    fg = (tilt_cursor == 0) ? BLACK : RED;
    LCD_Fill(20, BTN1_Y_START, 300, BTN1_Y_END, bg);
    LCD_ShowString(60, BTN1_Y_START + 14, "1.", 16, fg, bg);
    LCD_ShowChinese(76, BTN1_Y_START + 14, "接", fg, bg);
    LCD_ShowChinese(92, BTN1_Y_START + 14, "水", fg, bg);
    LCD_ShowChinese(108, BTN1_Y_START + 14, "果", fg, bg);

    /* 2. 打砖块 */
    bg = (tilt_cursor == 1) ? RED : BLACK;
    fg = (tilt_cursor == 1) ? BLACK : RED;
    LCD_Fill(20, BTN2_Y_START, 300, BTN2_Y_END, bg);
    LCD_ShowString(60, BTN2_Y_START + 14, "2.", 16, fg, bg);
    LCD_ShowChinese(76, BTN2_Y_START + 14, "打", fg, bg);
    LCD_ShowChinese(92, BTN2_Y_START + 14, "砖", fg, bg);
    LCD_ShowChinese(108, BTN2_Y_START + 14, "块", fg, bg);

    /* 3. 太空飞船 */
    bg = (tilt_cursor == 2) ? RED : BLACK;
    fg = (tilt_cursor == 2) ? BLACK : RED;
    LCD_Fill(20, BTN3_Y_START, 300, BTN3_Y_END, bg);
    LCD_ShowString(60, BTN3_Y_START + 14, "3.", 16, fg, bg);
    LCD_ShowChinese(76, BTN3_Y_START + 14, "太", fg, bg);
    LCD_ShowChinese(92, BTN3_Y_START + 14, "空", fg, bg);
    LCD_ShowChinese(108, BTN3_Y_START + 14, "飞", fg, bg);
    LCD_ShowChinese(124, BTN3_Y_START + 14, "船", fg, bg);
}

void ui_draw_page_home2(const struct tm *timeinfo, int8_t home2_cursor)
{
    char buf[32];

    ui_draw_unread_badge();

    if (timeinfo && timeinfo->tm_year > 120) {
        /* 第二屏首页同样显示到秒 */
        strftime(buf, sizeof(buf), "%H:%M:%S", timeinfo);
        LCD_Fill(100, 5, 240, 29, BLACK);
        LCD_ShowString(100, 5, buf, 24, RED, BLACK);

        strftime(buf, sizeof(buf), "%Y-%m-%d", timeinfo);
        LCD_Fill(100, 35, 240, 51, BLACK);
        LCD_ShowString(100, 35, buf, 16, RED, BLACK);
    }

    uint16_t fg, bg;

    /* 4. 消息 */
    bg = (home2_cursor == 0) ? RED : BLACK;
    fg = (home2_cursor == 0) ? BLACK : RED;
    LCD_Fill(20, BTN1_Y_START, 300, BTN1_Y_END, bg);
    LCD_ShowString(60, BTN1_Y_START + 14, "4.", 16, fg, bg);
    LCD_ShowChinese(76, BTN1_Y_START + 14, "消", fg, bg);
    LCD_ShowChinese(92, BTN1_Y_START + 14, "息", fg, bg);

    /* 5. 游戏 */
    bg = (home2_cursor == 1) ? RED : BLACK;
    fg = (home2_cursor == 1) ? BLACK : RED;
    LCD_Fill(20, BTN2_Y_START, 300, BTN2_Y_END, bg);
    LCD_ShowString(60, BTN2_Y_START + 14, "5.", 16, fg, bg);
    LCD_ShowChinese(76, BTN2_Y_START + 14, "游", fg, bg);
    LCD_ShowChinese(92, BTN2_Y_START + 14, "戏", fg, bg);

    /* 6. 设置（最下一项，45 再按返回第一屏且选中第 1 项） */
    bg = (home2_cursor == 2) ? RED : BLACK;
    fg = (home2_cursor == 2) ? BLACK : RED;
    LCD_Fill(20, BTN3_Y_START, 300, BTN3_Y_END, bg);
    LCD_ShowString(60, BTN3_Y_START + 14, "6.", 16, fg, bg);
    LCD_ShowChinese(76, BTN3_Y_START + 14, "设", fg, bg);
    LCD_ShowChinese(92, BTN3_Y_START + 14, "置", fg, bg);
}

/* --------------- 消息页（传呼机）布局与列表绘制 --------------- */
#define MSG_LIST_Y_START     60
#define MSG_LINE_HEIGHT      22
/** 列表行最大字节数（小字号时可显示更多字，约 278/12≈23 个汉字 *3 + 前缀） */
#define MSG_LIST_LINE_MAX_BYTES  80
#define MSG_LIST_MARGIN_X    20
#define MSG_LIST_X_END      300

static void clamp_msg_scroll_and_selection(int count, int *scroll_offset, int *selected_index)
{
    if (count <= 0) {
        *scroll_offset = 0;
        *selected_index = 0;
        return;
    }
    if (*selected_index < 0) *selected_index = 0;
    if (*selected_index >= count) *selected_index = count - 1;
    if (*scroll_offset < 0) *scroll_offset = 0;
    if (*selected_index < *scroll_offset) *scroll_offset = *selected_index;
    if (*selected_index >= *scroll_offset + UI_MSG_PAGE_LINES)
        *scroll_offset = *selected_index - UI_MSG_PAGE_LINES + 1;
    if (*scroll_offset > count - UI_MSG_PAGE_LINES && count >= UI_MSG_PAGE_LINES)
        *scroll_offset = count - UI_MSG_PAGE_LINES;
    if (*scroll_offset < 0) *scroll_offset = 0;
}

void ui_draw_page_image(void)
{
    /* 消息页：黑底 + 标题栏，内容区由 ui_draw_msg_list 绘制 */
    LCD_Fill(0, 0, 319, BACK_BTN_Y_START - 1, BLACK);
    LCD_ShowChinese(80, 20, "消", RED, BLACK);
    LCD_ShowChinese(96, 20, "息", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);
    LCD_Fill(MSG_LIST_MARGIN_X, MSG_LIST_Y_START, MSG_LIST_X_END, BACK_BTN_Y_START - 15, BLACK);
}

/* 在 src 中从开头起复制到 line：不超过 max_bytes，且总显示宽度不超过 max_pixels，不截断 UTF-8；ascii_w/cjk_w 与 LCD_ShowString_Mixed 字号一致 */
static size_t copy_line_utf8_safe_by_width(char *line, const char *src, size_t max_bytes, int max_pixels, int ascii_w, int cjk_w)
{
    size_t i = 0;
    int used_pixels = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (i < max_bytes && p[i]) {
        int ch_len = 1;
        if      ((p[i] & 0x80) == 0)           ch_len = 1;
        else if ((p[i] & 0xE0) == 0xC0)        ch_len = 2;
        else if ((p[i] & 0xF0) == 0xE0)        ch_len = 3;
        else if ((p[i] & 0xF8) == 0xF0)        ch_len = 4;
        if (i + ch_len > max_bytes) break;
        int w = (ch_len == 1) ? ascii_w : cjk_w;
        if (used_pixels + w > max_pixels) break;
        for (int k = 0; k < ch_len; k++) line[i + k] = (char)p[i + k];
        i += (size_t)ch_len;
        used_pixels += w;
    }
    line[i] = '\0';
    return i;
}

void ui_draw_msg_list(int scroll_offset, int selected_index)
{
    int count = msg_store_get_count();
    clamp_msg_scroll_and_selection(count, &scroll_offset, &selected_index);

    LCD_Fill(MSG_LIST_MARGIN_X, MSG_LIST_Y_START, MSG_LIST_X_END, BACK_BTN_Y_START - 15, LCD_BLACK);

    for (int i = 0; i < UI_MSG_PAGE_LINES; i++) {
        int logic_index = scroll_offset + i;
        if (logic_index >= count) break;
        pager_msg_t *msg = msg_store_get_by_index(logic_index);
        if (!msg) continue;

        uint16_t y = MSG_LIST_Y_START + i * MSG_LINE_HEIGHT;
        uint16_t fg = RED;
        uint16_t bg = BLACK;
        if (logic_index == selected_index) {
            fg = BLACK;
            bg = RED;
        }

        /* 列表用小字号 12：ASCII 6px，中文仍 16px（HZK16），可显示更多英文/数字 */
        int line_pixels = (MSG_LIST_X_END - MSG_LIST_MARGIN_X - 2);
        int ascii_w = 6, cjk_w = 16;
        char line_buf[MSG_LIST_LINE_MAX_BYTES + 4];
        const char *src = msg->content;
        size_t max_bytes = (size_t)MSG_LIST_LINE_MAX_BYTES;
        if (logic_index == selected_index) {
            line_buf[0] = '>';
            line_buf[1] = ' ';
            copy_line_utf8_safe_by_width(line_buf + 2, src, max_bytes - 2, line_pixels - ascii_w * 2, ascii_w, cjk_w);
        } else {
            copy_line_utf8_safe_by_width(line_buf, src, max_bytes, line_pixels, ascii_w, cjk_w);
        }

        LCD_Fill(MSG_LIST_MARGIN_X, y, MSG_LIST_X_END, y + MSG_LINE_HEIGHT - 1, bg);
        LCD_ShowString_Mixed(MSG_LIST_MARGIN_X + 2, y + 4, line_buf, fg, bg, 12);
    }
}

void ui_msg_page_handle_key(int key_code, int *scroll_offset, int *selected_index)
{
    int count = msg_store_get_count();
    if (count <= 0) return;
    clamp_msg_scroll_and_selection(count, scroll_offset, selected_index);

    switch (key_code) {
    case UI_MSG_KEY_UP:
        (*selected_index)--;
        if (*selected_index < 0) *selected_index = 0;
        if (*selected_index < *scroll_offset) *scroll_offset = *selected_index;
        break;
    case UI_MSG_KEY_DOWN:
        (*selected_index)++;
        if (*selected_index >= count) {
            /* 已在最底：再按跳到最开头一条 */
            *selected_index = 0;
            *scroll_offset = 0;
        } else if (*selected_index >= *scroll_offset + UI_MSG_PAGE_LINES) {
            *scroll_offset = *selected_index - UI_MSG_PAGE_LINES + 1;
        }
        break;
    case UI_MSG_KEY_ENTER:
        ui_msg_page_enter_detail(*selected_index);
        break;
    default:
        break;
    }
}

void ui_msg_page_enter_detail(int selected_index)
{
    (void)selected_index;
    /* 由 main 根据 s_msg_in_detail 切换列表/详情，详情内容由 ui_draw_msg_detail 绘制 */
}

/**
 * 绘制单条消息详情（全屏内容区：标题“详情”+ 正文 + 时间戳 + ENTER 返回提示）
 * 长内容分行显示（每行约 26 字符，最多约 6 行）。
 */
void ui_draw_msg_detail(int selected_index)
{
    pager_msg_t *msg = msg_store_get_by_index(selected_index);
    LCD_Fill(0, 0, 319, BACK_BTN_Y_START - 1, BLACK);
    LCD_ShowChinese(80, 20, "详", RED, BLACK);
    LCD_ShowChinese(96, 20, "情", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);
    LCD_Fill(MSG_LIST_MARGIN_X, MSG_LIST_Y_START, MSG_LIST_X_END, BACK_BTN_Y_START - 15, BLACK);

    if (!msg) {
        LCD_ShowString(MSG_LIST_MARGIN_X + 2, MSG_LIST_Y_START + 20, "(no message)", 12, RED, BLACK);
        return;
    }

    /* 仅点进详情才算已读，列表选中不高亮不标记已读 */
    msg_store_mark_read(selected_index);

    /* 时间戳（简易格式） */
    char buf[32];
    struct tm t;
    time_t ts = (time_t)msg->timestamp;
    localtime_r(&ts, &t);
    snprintf(buf, sizeof(buf), "%02d/%02d %02d:%02d", t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
    LCD_ShowString(MSG_LIST_MARGIN_X + 2, MSG_LIST_Y_START + 2, buf, 12, RED, BLACK);

    /* 全宽显示：按像素宽度截断（字号 16：ASCII 8px，中文 16px），最多 6 行 */
    const int line_pixels = MSG_LIST_X_END - MSG_LIST_MARGIN_X - 2;
    const int ascii_w = 8, cjk_w = 16;
    const int line_h = 18;
    const int max_rows = 6;
    int y = MSG_LIST_Y_START + 24;
    const char *cur = msg->content;
    char line[MSG_LIST_LINE_MAX_BYTES + 4];
    for (int row = 0; row < max_rows && cur[0]; row++) {
        size_t n = copy_line_utf8_safe_by_width(line, cur, sizeof(line) - 1, line_pixels, ascii_w, cjk_w);
        if (n == 0) break;
        line[n] = '\0';
        LCD_ShowString_Mixed(MSG_LIST_MARGIN_X + 2, y + row * line_h, line, RED, BLACK, 16);
        cur += n;
    }

    LCD_ShowString(MSG_LIST_MARGIN_X + 2, BACK_BTN_Y_START - 22, "ENTER: Back", 12, RED, BLACK);
}

/* --------------- AI 回答页（照搬消息页布局） --------------- */
static void clamp_ai_scroll_and_selection(int count, int *scroll_offset, int *selected_index)
{
    if (count <= 0) {
        *scroll_offset = 0;
        *selected_index = 0;
        return;
    }
    if (*selected_index < 0) *selected_index = 0;
    if (*selected_index >= count) *selected_index = count - 1;
    if (*scroll_offset < 0) *scroll_offset = 0;
    if (*selected_index < *scroll_offset) *scroll_offset = *selected_index;
    if (*selected_index >= *scroll_offset + UI_MSG_PAGE_LINES)
        *scroll_offset = *selected_index - UI_MSG_PAGE_LINES + 1;
    if (*scroll_offset > count - UI_MSG_PAGE_LINES && count >= UI_MSG_PAGE_LINES)
        *scroll_offset = count - UI_MSG_PAGE_LINES;
    if (*scroll_offset < 0) *scroll_offset = 0;
}

void ui_draw_page_ai_answer(void)
{
    LCD_Fill(0, 0, 319, BACK_BTN_Y_START - 1, BLACK);
    LCD_ShowString(60, 20, "AI", 16, RED, BLACK);
    LCD_ShowChinese(92, 20, "回", RED, BLACK);
    LCD_ShowChinese(108, 20, "答", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);
    LCD_Fill(MSG_LIST_MARGIN_X, MSG_LIST_Y_START, MSG_LIST_X_END, BACK_BTN_Y_START - 15, BLACK);
}

void ui_draw_ai_list(int scroll_offset, int selected_index)
{
    int count = ai_answer_store_get_count();
    clamp_ai_scroll_and_selection(count, &scroll_offset, &selected_index);

    LCD_Fill(MSG_LIST_MARGIN_X, MSG_LIST_Y_START, MSG_LIST_X_END, BACK_BTN_Y_START - 15, LCD_BLACK);

    for (int i = 0; i < UI_MSG_PAGE_LINES; i++) {
        int logic_index = scroll_offset + i;
        if (logic_index >= count) break;
        ai_answer_item_t *item = ai_answer_store_get_by_index(logic_index);
        if (!item) continue;

        uint16_t y = MSG_LIST_Y_START + i * MSG_LINE_HEIGHT;
        uint16_t fg = RED, bg = BLACK;
        if (logic_index == selected_index) { fg = BLACK; bg = RED; }

        int line_pixels = (MSG_LIST_X_END - MSG_LIST_MARGIN_X - 2);
        int ascii_w = 6, cjk_w = 16;
        char line_buf[MSG_LIST_LINE_MAX_BYTES + 4];
        const char *src = item->content;
        size_t src_len = strlen(src);
        size_t max_bytes = (size_t)MSG_LIST_LINE_MAX_BYTES;
        if (max_bytes > src_len) max_bytes = src_len;
        if (logic_index == selected_index) {
            line_buf[0] = '>';
            line_buf[1] = ' ';
            copy_line_utf8_safe_by_width(line_buf + 2, src, (max_bytes > 2) ? max_bytes - 2 : 0, line_pixels - ascii_w * 2, ascii_w, cjk_w);
        } else {
            copy_line_utf8_safe_by_width(line_buf, src, max_bytes, line_pixels, ascii_w, cjk_w);
        }
        LCD_Fill(MSG_LIST_MARGIN_X, y, MSG_LIST_X_END, y + MSG_LINE_HEIGHT - 1, bg);
        LCD_ShowString_Mixed(MSG_LIST_MARGIN_X + 2, y + 4, line_buf, fg, bg, 12);
    }
}

void ui_ai_page_handle_key(int key_code, int *scroll_offset, int *selected_index)
{
    int count = ai_answer_store_get_count();
    if (count <= 0) return;
    clamp_ai_scroll_and_selection(count, scroll_offset, selected_index);
    switch (key_code) {
    case UI_MSG_KEY_UP:
        (*selected_index)--;
        if (*selected_index < 0) *selected_index = 0;
        if (*selected_index < *scroll_offset) *scroll_offset = *selected_index;
        break;
    case UI_MSG_KEY_DOWN:
        (*selected_index)++;
        if (*selected_index >= count) {
            *selected_index = 0;
            *scroll_offset = 0;
        } else if (*selected_index >= *scroll_offset + UI_MSG_PAGE_LINES) {
            *scroll_offset = *selected_index - UI_MSG_PAGE_LINES + 1;
        }
        break;
    default:
        break;
    }
}

void ui_draw_ai_detail(int selected_index)
{
    ai_answer_item_t *item = ai_answer_store_get_by_index(selected_index);
    LCD_Fill(0, 0, 319, BACK_BTN_Y_START - 1, BLACK);
    LCD_ShowString(60, 20, "AI", 16, RED, BLACK);
    LCD_ShowChinese(92, 20, "回", RED, BLACK);
    LCD_ShowChinese(108, 20, "答", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);
    LCD_Fill(MSG_LIST_MARGIN_X, MSG_LIST_Y_START, MSG_LIST_X_END, BACK_BTN_Y_START - 15, BLACK);

    if (!item) {
        LCD_ShowString(MSG_LIST_MARGIN_X + 2, MSG_LIST_Y_START + 20, "(no content)", 12, RED, BLACK);
        return;
    }
    ai_answer_store_mark_read(selected_index);

    char buf[32];
    struct tm t;
    time_t ts = (time_t)item->timestamp;
    localtime_r(&ts, &t);
    snprintf(buf, sizeof(buf), "%02d/%02d %02d:%02d", t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
    LCD_ShowString(MSG_LIST_MARGIN_X + 2, MSG_LIST_Y_START + 2, buf, 12, RED, BLACK);

    /* 全宽显示：按像素宽度截断（字号 16：ASCII 8px，中文 16px），最多 6 行；用 content 长度限制，避免读越界产生乱码 */
    const int line_pixels = MSG_LIST_X_END - MSG_LIST_MARGIN_X - 2;
    const int ascii_w = 8, cjk_w = 16;
    const int line_h = 18;
    const int max_rows = 6;
    int y = MSG_LIST_Y_START + 24;
    const char *cur = item->content;
    size_t content_len = strlen(item->content);
    size_t offset = 0;
    char line[MSG_LIST_LINE_MAX_BYTES + 4];
    for (int row = 0; row < max_rows && offset < content_len; row++) {
        size_t remain = content_len - offset;
        size_t max_line = remain;
        if (max_line > sizeof(line) - 1) max_line = sizeof(line) - 1;
        size_t n = copy_line_utf8_safe_by_width(line, cur, max_line, line_pixels, ascii_w, cjk_w);
        if (n == 0) break;
        line[n] = '\0';
        LCD_ShowString_Mixed(MSG_LIST_MARGIN_X + 2, y + row * line_h, line, RED, BLACK, 16);
        cur += n;
        offset += n;
    }
    LCD_ShowString(MSG_LIST_MARGIN_X + 2, BACK_BTN_Y_START - 22, "ENTER: Back", 12, RED, BLACK);
}

void ui_draw_page_settings(uint8_t bl_percent, uint32_t sleep_timeout_ms, int8_t settings_cursor)
{
    LCD_Fill(0, 0, 319, 199, BLACK);
    LCD_ShowChinese(80, 20, "设", RED, BLACK);
    LCD_ShowChinese(96, 20, "置", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);

    uint16_t fg, bg;

    /* 两个设置项：0=息屏时间，1=亮度 */
    bg = (settings_cursor == 0) ? RED : BLACK;
    fg = (settings_cursor == 0) ? BLACK : RED;
    LCD_Fill(20, 70, 300, 110, bg);
    LCD_ShowChinese(40, 82, "息", fg, bg);
    LCD_ShowChinese(56, 82, "屏", fg, bg);
    LCD_ShowChinese(72, 82, "时", fg, bg);
    LCD_ShowChinese(88, 82, "间", fg, bg);
    char buf[20];
    uint32_t sec = sleep_timeout_ms / 1000;
    snprintf(buf, sizeof(buf), "%lus", (unsigned long)sec);
    LCD_ShowString(160, 82, buf, 16, fg, bg);

    /* 行 2：亮度 */
    bg = (settings_cursor == 1) ? RED : BLACK;
    fg = (settings_cursor == 1) ? BLACK : RED;
    LCD_Fill(20, 120, 300, 160, bg);
    LCD_ShowChinese(40, 132, "亮", fg, bg);
    LCD_ShowChinese(56, 132, "度", fg, bg);
    snprintf(buf, sizeof(buf), "%d%%", bl_percent);
    LCD_ShowString(160, 132, buf, 16, fg, bg);

    /* 亮度进度条 */
    uint16_t bar_len = (uint16_t)((uint32_t)bl_percent * 200 / 100);
    LCD_Fill(60, 170, 260, 180, BLACK);
    if (bar_len > 0) {
        LCD_Fill(60, 170, 60 + bar_len, 180, RED);
    }
}

void ui_draw_page_game_menu(int8_t game_cursor)
{
    uint16_t fg, bg;
    int page = (game_cursor >= 3) ? 1 : 0;
    int row = (page == 0) ? game_cursor : (game_cursor - 3);

    LCD_ShowChinese(120, 20, "游", RED, BLACK);
    LCD_ShowChinese(136, 20, "戏", RED, BLACK);
    LCD_Fill(0, 50, 319, 52, RED);

    if (page == 0) {
        /* 第1页：1.飞翔的小鸟 2.贪吃蛇 3.俄罗斯方块 */
        bg = (row == 0) ? RED : BLACK;
        fg = (row == 0) ? BLACK : RED;
        LCD_Fill(20, BTN1_Y_START, 300, BTN1_Y_END, bg);
        LCD_ShowString(60, BTN1_Y_START + 14, "1.", 16, fg, bg);
        LCD_ShowChinese(76, BTN1_Y_START + 14, "飞", fg, bg);
        LCD_ShowChinese(92, BTN1_Y_START + 14, "翔", fg, bg);
        LCD_ShowChinese(108, BTN1_Y_START + 14, "的", fg, bg);
        LCD_ShowChinese(124, BTN1_Y_START + 14, "小", fg, bg);
        LCD_ShowChinese(140, BTN1_Y_START + 14, "鸟", fg, bg);

        bg = (row == 1) ? RED : BLACK;
        fg = (row == 1) ? BLACK : RED;
        LCD_Fill(20, BTN2_Y_START, 300, BTN2_Y_END, bg);
        LCD_ShowString(60, BTN2_Y_START + 14, "2.", 16, fg, bg);
        LCD_ShowChinese(76, BTN2_Y_START + 14, "贪", fg, bg);
        LCD_ShowChinese(92, BTN2_Y_START + 14, "吃", fg, bg);
        LCD_ShowChinese(108, BTN2_Y_START + 14, "蛇", fg, bg);

        bg = (row == 2) ? RED : BLACK;
        fg = (row == 2) ? BLACK : RED;
        LCD_Fill(20, BTN3_Y_START, 300, BTN3_Y_END, bg);
        LCD_ShowString(60, BTN3_Y_START + 14, "3.", 16, fg, bg);
        LCD_ShowChinese(76, BTN3_Y_START + 14, "俄", fg, bg);
        LCD_ShowChinese(92, BTN3_Y_START + 14, "罗", fg, bg);
        LCD_ShowChinese(108, BTN3_Y_START + 14, "斯", fg, bg);
        LCD_ShowChinese(124, BTN3_Y_START + 14, "方", fg, bg);
        LCD_ShowChinese(140, BTN3_Y_START + 14, "块", fg, bg);
    } else {
        /* 第2页：4.接水果 5.打砖块 6.太空飞船 */
        bg = (row == 0) ? RED : BLACK;
        fg = (row == 0) ? BLACK : RED;
        LCD_Fill(20, BTN1_Y_START, 300, BTN1_Y_END, bg);
        LCD_ShowString(60, BTN1_Y_START + 14, "4.", 16, fg, bg);
        LCD_ShowChinese(76, BTN1_Y_START + 14, "接", fg, bg);
        LCD_ShowChinese(92, BTN1_Y_START + 14, "水", fg, bg);
        LCD_ShowChinese(108, BTN1_Y_START + 14, "果", fg, bg);

        bg = (row == 1) ? RED : BLACK;
        fg = (row == 1) ? BLACK : RED;
        LCD_Fill(20, BTN2_Y_START, 300, BTN2_Y_END, bg);
        LCD_ShowString(60, BTN2_Y_START + 14, "5.", 16, fg, bg);
        LCD_ShowChinese(76, BTN2_Y_START + 14, "打", fg, bg);
        LCD_ShowChinese(92, BTN2_Y_START + 14, "砖", fg, bg);
        LCD_ShowChinese(108, BTN2_Y_START + 14, "块", fg, bg);

        bg = (row == 2) ? RED : BLACK;
        fg = (row == 2) ? BLACK : RED;
        LCD_Fill(20, BTN3_Y_START, 300, BTN3_Y_END, bg);
        LCD_ShowString(60, BTN3_Y_START + 14, "6.", 16, fg, bg);
        LCD_ShowChinese(76, BTN3_Y_START + 14, "太", fg, bg);
        LCD_ShowChinese(92, BTN3_Y_START + 14, "空", fg, bg);
        LCD_ShowChinese(108, BTN3_Y_START + 14, "飞", fg, bg);
        LCD_ShowChinese(124, BTN3_Y_START + 14, "船", fg, bg);
    }
}
