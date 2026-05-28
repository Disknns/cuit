/**
 * @file font_driver.h
 * @brief 字库驱动模块：从 Flash 分区读取 HZK16 点阵并显示
 *
 * 适用于 ESP32-S3 寻呼机项目，字库存放在自定义分区 "my_font"（0x80000 字节）。
 * 仅在信息界面需要显示汉字时调用本模块的查找/显示接口，避免在其他界面频繁读 Flash。
 */

#ifndef FONT_DRIVER_H
#define FONT_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------- */
/* 外部依赖（由 LCD 驱动提供，未实现时可用 LCD_Fill(x,y,x,y,color) 替代）       */
/* --------------------------------------------------------------------------- */

extern void LCD_DrawPoint(int x, int y, uint16_t color);

/* --------------------------------------------------------------------------- */
/* 初始化与点阵读取                                                             */
/* --------------------------------------------------------------------------- */

/**
 * @brief 初始化字库驱动，查找并保存 "my_font" 分区句柄
 * @return true 成功，false 未找到分区或失败
 */
bool font_init(void);

/**
 * @brief 从 Flash 字库分区读取一个 16x16 汉字的 32 字节点阵
 * @param gbk_code 2 字节 GBK 编码（高字节在前），例如 0xB0A1
 * @param out_buf  输出缓冲区，至少 32 字节
 * @return true 读取成功，false 参数无效或越界或未初始化
 */
bool font_get_bitmap(uint16_t gbk_code, uint8_t *out_buf);

/* --------------------------------------------------------------------------- */
/* 显示接口                                                                     */
/* --------------------------------------------------------------------------- */

/**
 * @brief 在指定坐标显示一个汉字（16x16 点阵，按 GBK 编码从 Flash 字库绘制）
 * @param x        左上角 x
 * @param y        左上角 y
 * @param gbk_code GBK 编码（如 0xB0A1）
 * @param color    前景色（RGB565）
 * @note 与 lcd.c 中 LCD_ShowChinese 区分，本函数按编码查字库，仅信息界面调用
 */
void LCD_ShowChineseByCode(int x, int y, uint16_t gbk_code, uint16_t color);

/**
 * @brief 混合显示 UTF-8 字符串（ASCII 用 LCD_ShowChar，中文用字库）
 * @param x         起始 x
 * @param y         起始 y
 * @param str       UTF-8 字符串（以 '\\0' 结尾）
 * @param fg_color  前景色（RGB565）
 * @param bg_color  背景色（与行底一致）
 * @param font_size 字号 12 或 16；0 表示 16，列表用 12 可显示更多字
 */
void LCD_ShowString_Mixed(int x, int y, const char *str, uint16_t fg_color,
                          uint16_t bg_color, uint8_t font_size);

/* --------------------------------------------------------------------------- */
/* UTF-8 转码                                                                   */
/* --------------------------------------------------------------------------- */

/**
 * @brief UTF-8 转 GBK（2 字节）
 * @param utf8 指向 UTF-8 序列的指针（1 字节 ASCII 或 3 字节中文），函数内会推进指针
 * @param gbk  输出 GBK 编码（2 字节）
 * @return 消耗的 UTF-8 字节数：1=ASCII（gbk 高字节为 0），3=中文，0=错误/结束
 */
int utf8_to_gbk(const uint8_t **utf8, uint16_t *gbk);

#ifdef __cplusplus
}
#endif

#endif /* FONT_DRIVER_H */
