/**
 * @file ai_llm.h
 * @brief ESP32 直连 DeepSeek Chat API，给定问题返回回复文本（HTTPS）
 */

#ifndef AI_LLM_H
#define AI_LLM_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * 向 DeepSeek 发送问题并取回回复内容。
 * @param question  用户问题（UTF-8）
 * @param out_buf   输出缓冲区，写入 content 文本，截断到 out_len-1 并保证 \\0 结尾
 * @param out_len   out_buf 容量（字节）
 * @return          true 成功，false 网络/HTTP/解析失败
 */
bool ai_llm_fetch(const char *question, char *out_buf, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif /* AI_LLM_H */
