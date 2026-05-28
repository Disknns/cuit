/**
 * @file ai_answer_store.h
 * @brief AI 回答存储 - 与 msg_store 同结构，专用于网页/App 询问后下发的 AI 回答
 * 消息页(msg_store)仅做网页或 App 主动发来的消息。
 */

#ifndef AI_ANSWER_STORE_H
#define AI_ANSWER_STORE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AI_ANSWER_CONTENT_MAX_LEN  256
#define AI_ANSWER_STORE_CAPACITY   20

typedef struct {
    uint32_t timestamp;
    char     content[AI_ANSWER_CONTENT_MAX_LEN];
    bool     is_read;
} ai_answer_item_t;

void ai_answer_store_init(void);
bool ai_answer_store_add(const char *text);
ai_answer_item_t *ai_answer_store_get_by_index(int index);
int ai_answer_store_get_count(void);
int ai_answer_store_get_unread_count(void);
bool ai_answer_store_mark_read(int index);
bool ai_answer_store_remove(int index);
bool ai_answer_store_get_and_clear_refresh_flag(void);

#ifdef __cplusplus
}
#endif

#endif /* AI_ANSWER_STORE_H */
