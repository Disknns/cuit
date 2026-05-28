/*
 * LCD 驱动与绘图接口 (ILI9341 8080 并口)
 * 颜色、布局宏供 main 与 lcd 共用
 */

#ifndef LCD_H
#define LCD_H

#include <stdint.h>

// --- LCD 8080 并口引脚 ---
#define LCD_PIN_D0      11
#define LCD_PIN_D1      12
#define LCD_PIN_D2      13
#define LCD_PIN_D3      14
#define LCD_PIN_D4      15
#define LCD_PIN_D5      16
#define LCD_PIN_D6      17
#define LCD_PIN_D7      18
#define LCD_PIN_PCLK    8
#define LCD_PIN_CS      6
#define LCD_PIN_DC      7
#define LCD_PIN_RST     3
#define LCD_PIN_BL      9

// --- 颜色 (RGB565: RRRRR GGGGGG BBBBB，16 位) ---
#define LCD_BLACK   0x0000
#define LCD_WHITE   0xFFFF
#define LCD_RED     0x1818
#define LCD_GREEN   0x07E0
#define LCD_BLUE    0x001F
#define LCD_YELLOW  0xFFE0
#define LCD_GRAY    0x8410

// --- 布局参数 (Pixels) ---
#define BTN_HEIGHT      45
#define GAP             15

#define BTN1_Y_START    60
#define BTN1_Y_END      (BTN1_Y_START + BTN_HEIGHT)

#define BTN2_Y_START    (BTN1_Y_END + GAP)
#define BTN2_Y_END      (BTN2_Y_START + BTN_HEIGHT)

#define BTN3_Y_START    (BTN2_Y_END + GAP)
#define BTN3_Y_END      (BTN3_Y_START + BTN_HEIGHT)

#define BACK_BTN_Y_START 200
#define BACK_BTN_Y_END   240

// 兼容旧代码：main 中使用的颜色名映射到 LCD_ 前缀
#define BLACK   LCD_BLACK
#define WHITE   LCD_WHITE
#define GREEN   LCD_GREEN
#define RED     LCD_RED
#define BLUE    LCD_BLUE
#define YELLOW  LCD_YELLOW
#define GRAY    LCD_GRAY

/**
 * 初始化 LCD：GPIO、8080 总线、Panel、背光与清屏。
 * 在 app_main 中调用一次即可。
 */
void lcd_init(void);

void LCD_Fill(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color);
/** 画单点，供字库等模块使用 */
void LCD_DrawPoint(int x, int y, uint16_t color);
void LCD_ShowChar(uint16_t x, uint16_t y, char num, uint8_t size, uint16_t fg_color, uint16_t bg_color);
void LCD_ShowString(uint16_t x, uint16_t y, char *p, uint8_t size, uint16_t fg_color, uint16_t bg_color);
void LCD_ShowChinese(uint16_t x, uint16_t y, char *s, uint16_t fg_color, uint16_t bg_color);

/** 显示 RGB565 位图，data 为 w*h*2 字节，每像素高字节在前 */
void LCD_ShowImage(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint8_t *data);

/** 设置背光亮度百分比（0~100），使用 LEDC PWM 驱动 LCD_PIN_BL */
void lcd_set_backlight_percent(uint8_t percent);

#endif /* LCD_H */
