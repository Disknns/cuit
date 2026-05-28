/**
 * @file font_driver.c
 * @brief 字库驱动实现：从 Flash 分区 "my_font" 读取 HZK16 点阵并显示
 *
 * 仅在信息界面需要显示汉字时调用本模块，避免在其他界面频繁读 Flash。
 */

#include "font_driver.h"
#include "lcd.h"
#include "utf8_gbk_3500.h"
#include "esp_log.h"
#include "esp_partition.h"
#include <string.h>

static const char *TAG = "font_driver";

/** 字库分区句柄，font_init 成功后有效 */
static const esp_partition_t *s_font_partition = NULL;

#define HZK16_BYTES_PER_CHAR  32   /**< HZK16 单字点阵字节数 */
#define GB2312_AREAS          94   /**< GB2312 每区字符数 */

/* --------------------------------------------------------------------------- */
/* 初始化                                                                      */
/* --------------------------------------------------------------------------- */

bool font_init(void)
{
    if (s_font_partition != NULL) {
        return true;
    }
    s_font_partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "my_font");
    if (s_font_partition == NULL) {
        ESP_LOGE(TAG, "partition 'my_font' not found");
        return false;
    }
    ESP_LOGI(TAG, "font partition 'my_font' found, size=0x%x", (unsigned)s_font_partition->size);
    return true;
}

/* --------------------------------------------------------------------------- */
/* 点阵读取                                                                    */
/* --------------------------------------------------------------------------- */

bool font_get_bitmap(uint16_t gbk_code, uint8_t *out_buf)
{
    if (out_buf == NULL || s_font_partition == NULL) {
        return false;
    }

    uint8_t high = (uint8_t)(gbk_code >> 8);
    uint8_t low  = (uint8_t)(gbk_code & 0xFF);

    /* 区码/位码 0xA1~0xFE，共 94 区×94 位 */
    if (high < 0xA1 || high > 0xFE || low < 0xA1 || low > 0xFE) {
        ESP_LOGW(TAG, "invalid gbk: 0x%04X", (unsigned)gbk_code);
        return false;
    }

    /* 偏移 = ((区 - 0xA1) * 94 + (位 - 0xA1)) * 32 */
    uint32_t offset = ((uint32_t)(high - 0xA1) * GB2312_AREAS + (low - 0xA1)) * HZK16_BYTES_PER_CHAR;

    /* 边界检查 */
    if (offset + HZK16_BYTES_PER_CHAR > s_font_partition->size) {
        ESP_LOGE(TAG, "font offset 0x%lX + 32 > partition size", (unsigned long)offset);
        return false;
    }

    esp_err_t err = esp_partition_read(s_font_partition, offset, out_buf, HZK16_BYTES_PER_CHAR);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "partition read failed %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

/* --------------------------------------------------------------------------- */
/* 显示汉字（16x16）                                                            */
/* --------------------------------------------------------------------------- */

void LCD_ShowChineseByCode(int x, int y, uint16_t gbk_code, uint16_t color)
{
    uint8_t bitmap[HZK16_BYTES_PER_CHAR];
    if (!font_get_bitmap(gbk_code, bitmap)) {
        return;
    }

    /* 16 行，每行 2 字节，高位在前、从左到右 */
    for (int row = 0; row < 16; row++) {
        uint8_t *row_ptr = &bitmap[row * 2];
        for (int col = 0; col < 16; col++) {
            uint8_t byte_idx = col / 8;
            uint8_t bit_idx  = 7 - (col % 8);
            if ((row_ptr[byte_idx] >> bit_idx) & 1) {
                LCD_DrawPoint(x + col, y + row, color);
            }
        }
    }
}

/* --------------------------------------------------------------------------- */
/* UTF-8 解码与 Unicode→GBK 查表                                               */
/* --------------------------------------------------------------------------- */

/**
 * @brief 从 p 解码一个 UTF-8 字符，返回消耗字节数和 Unicode 码点（BMP）
 * @param p         UTF-8 序列指针
 * @param codepoint 输出码点，无效或超 BMP 时为 0
 * @return 消耗的字节数
 */
static int utf8_decode(const uint8_t *p, uint16_t *codepoint)
{
    if (p[0] < 0x80) {
        *codepoint = (uint16_t)p[0];
        return 1;
    }
    if ((p[0] & 0xE0) == 0xC0) {
        if (p[1] == 0 || (p[1] & 0xC0) != 0x80) {
            *codepoint = 0;
            return 1;
        }
        *codepoint = (uint16_t)(((p[0] & 0x1F) << 6) | (p[1] & 0x3F));
        return 2;
    }
    if ((p[0] & 0xF0) == 0xE0) {
        if (p[1] == 0 || (p[1] & 0xC0) != 0x80 || p[2] == 0 || (p[2] & 0xC0) != 0x80) {
            *codepoint = 0;
            return 1;
        }
        uint32_t u = ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        *codepoint = (u <= 0xFFFF) ? (uint16_t)u : 0;
        return 3;
    }
    if ((p[0] & 0xF8) == 0xF0) {
        if (p[1] == 0 || (p[1] & 0xC0) != 0x80 || p[2] == 0 || (p[2] & 0xC0) != 0x80 || p[3] == 0 || (p[3] & 0xC0) != 0x80) {
            *codepoint = 0;
            return 1;
        }
        *codepoint = 0;  /* U+10000 以上不处理 */
        return 4;
    }
    *codepoint = 0;
    return 1;  /* 非法首字节，跳过 1 字节 */
}

/**
 * @brief 在 s_unicode_to_gbk_3500 中二分查找 Unicode 码点
 * @param unicode Unicode 码点
 * @return 对应 GBK 编码，未找到为 0
 */
static uint16_t unicode_to_gbk_lookup(uint16_t unicode)
{
    int lo = 0;
    int hi = (int)UTF8_GBK_3500_COUNT - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        uint16_t u = s_unicode_to_gbk_3500[mid].unicode;
        if (u == unicode) {
            return s_unicode_to_gbk_3500[mid].gbk;
        }
        if (u < unicode) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return 0;
}

int utf8_to_gbk(const uint8_t **utf8, uint16_t *gbk)
{
    if (utf8 == NULL || *utf8 == NULL || gbk == NULL) {
        return 0;
    }
    const uint8_t *p = *utf8;
    if (p[0] == 0) {
        return 0;
    }

    /* ASCII 单字节，直接作为 GBK 低字节 */
    if (p[0] < 0x80) {
        *gbk = (uint16_t)p[0];
        *utf8 = p + 1;
        return 1;
    }

    /* 多字节 UTF-8：解码后查 Unicode→GBK 表 */
    uint16_t codepoint = 0;
    int len = utf8_decode(p, &codepoint);
    if (len <= 0) {
        return 0;
    }
    *utf8 = p + len;
    if (codepoint < 0x80) {
        *gbk = codepoint;
        return len;
    }
    /* BOM (U+FEFF)：仅消费字节，不绘制不占位，用 0xFFFF 表示跳过 */
    if (codepoint == 0xFEFF) {
        *gbk = 0xFFFF;
        return len;
    }
    /* 全角 U+FF01..U+FF5E → 半角，用 0xFF00|byte 表示按 ASCII 绘制 */
    if (codepoint >= 0xFF01 && codepoint <= 0xFF5E) {
        *gbk = (uint16_t)(0xFF00 | (codepoint - 0xFF01 + 0x21));
        return len;
    }
    *gbk = unicode_to_gbk_lookup(codepoint);
    return len;
}

/* --------------------------------------------------------------------------- */
/* 混合字符串显示                                                              */
/* --------------------------------------------------------------------------- */

#define MIXED_CHAR_SIZE_DEFAULT  16   /**< 混合显示默认字号，列表可用 12 */

static inline int mixed_char_width_ascii(uint8_t font_size)
{
    return (font_size == 12) ? 6 : 8;
}
static inline int mixed_char_width_cjk(uint8_t font_size)
{
    (void)font_size;
    return 16;  /* 中文使用 HZK16，无 12px 字库 */
}

void LCD_ShowString_Mixed(int x, int y, const char *str, uint16_t fg_color, uint16_t bg_color, uint8_t font_size)
{
    if (str == NULL) {
        return;
    }
    if (font_size == 0) {
        font_size = MIXED_CHAR_SIZE_DEFAULT;
    }
    if (font_size != 12 && font_size != 16) {
        font_size = 16;
    }

    const uint8_t *p = (const uint8_t *)str;
    uint16_t cur_x = x;
    int w_ascii = mixed_char_width_ascii(font_size);
    int w_cjk   = mixed_char_width_cjk(font_size);

    while (*p) {
        uint16_t gbk = 0;
        int n = utf8_to_gbk(&p, &gbk);
        if (n == 0) {
            break;
        }
        if (n == 1) {
            LCD_ShowChar(cur_x, y, (char)(gbk & 0xFF), font_size, fg_color, bg_color);
            cur_x += w_ascii;
        } else {
            if (gbk == 0xFFFF) {
                /* BOM 不画不占位 */
            } else if ((gbk & 0xFF00) == 0xFF00) {
                LCD_ShowChar(cur_x, y, (char)(gbk & 0xFF), font_size, fg_color, bg_color);
                cur_x += w_ascii;
            } else if (gbk != 0) {
                LCD_ShowChineseByCode(cur_x, y, gbk, fg_color);
                cur_x += w_cjk;
            } else {
                cur_x += w_ascii;
            }
        }
    }
}
