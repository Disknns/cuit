/**
 * 由 gen_utf8_gbk_3500.py 从 3500.txt 生成，Unicode → GBK 转码表（按 unicode 升序，供二分查找）
 */
#ifndef UTF8_GBK_3500_H
#define UTF8_GBK_3500_H

#include <stdint.h>

#define UTF8_GBK_3500_COUNT 3495

typedef struct {
    uint16_t unicode;
    uint16_t gbk;
} utf8_gbk_entry_t;

extern const utf8_gbk_entry_t s_unicode_to_gbk_3500[UTF8_GBK_3500_COUNT];

#endif
