#!/usr/bin/env python3
"""
从 3500.txt 生成 Unicode→GBK 转码表（utf8_gbk_3500.c / utf8_gbk_3500.h）。
只处理第二行「现代汉语常用3500字」连续汉字，按 Unicode 排序、去重。
"""
import os
import sys

def main():
    # 脚本位于 main/Ui/；输入 3500.txt 在项目根目录，输出到 main/Font/
    script_dir = os.path.dirname(os.path.abspath(__file__))
    main_dir = os.path.dirname(script_dir)
    project_root = os.path.dirname(main_dir)
    input_path = os.path.join(project_root, "3500.txt")
    if len(sys.argv) > 1:
        input_path = sys.argv[1]
    font_dir = os.path.join(main_dir, "Font")
    out_c = os.path.join(font_dir, "utf8_gbk_3500.c")
    out_h = os.path.join(font_dir, "utf8_gbk_3500.h")
    if len(sys.argv) > 2:
        out_c = sys.argv[2]
    if len(sys.argv) > 3:
        out_h = sys.argv[3]

    with open(input_path, "r", encoding="utf-8") as f:
        lines = f.readlines()

    # 第二行为常用 3500 字（索引 1）
    line = lines[1].strip()
    seen = set()
    entries = []
    for c in line:
        if c in seen:
            continue
        seen.add(c)
        try:
            gbk = c.encode("gbk")
        except UnicodeEncodeError:
            continue
        if len(gbk) != 2:
            continue
        codepoint = ord(c)
        if codepoint > 0xFFFF:
            continue
        gbk_val = (gbk[0] << 8) | gbk[1]
        entries.append((codepoint, gbk_val))

    entries.sort(key=lambda x: x[0])
    count = len(entries)

    # 写 .h
    with open(out_h, "w", encoding="utf-8") as f:
        f.write("""/**
 * 由 gen_utf8_gbk_3500.py 从 3500.txt 生成，Unicode → GBK 转码表（按 unicode 升序，供二分查找）
 */
#ifndef UTF8_GBK_3500_H
#define UTF8_GBK_3500_H

#include <stdint.h>

#define UTF8_GBK_3500_COUNT %u

typedef struct {
    uint16_t unicode;
    uint16_t gbk;
} utf8_gbk_entry_t;

extern const utf8_gbk_entry_t s_unicode_to_gbk_3500[UTF8_GBK_3500_COUNT];

#endif
""" % count)

    # 写 .c：每行若干项以控制行宽
    with open(out_c, "w", encoding="utf-8") as f:
        f.write("""/**
 * Unicode → GBK 转码表（现代汉语常用 3500 字），由 gen_utf8_gbk_3500.py 生成
 */
#include "utf8_gbk_3500.h"

const utf8_gbk_entry_t s_unicode_to_gbk_3500[UTF8_GBK_3500_COUNT] = {
""")
        per_line = 6
        for i in range(0, count, per_line):
            chunk = entries[i:i + per_line]
            parts = [" { 0x%04X, 0x%04X }" % (u, g) for u, g in chunk]
            f.write("    " + ", ".join(parts))
            if i + per_line < count:
                f.write(",")
            f.write("\n")
        f.write("};\n")

    print("Generated %u entries -> %s, %s" % (count, out_c, out_h))
    return 0

if __name__ == "__main__":
    sys.exit(main())
