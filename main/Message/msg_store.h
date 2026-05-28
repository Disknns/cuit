/**
 * @file msg_store.h
 * @brief 消息存储模块 (Data Store) - 定长环形缓冲区，FIFO，线程安全
 *
 * 供 Web 等写入、UI 任务读取。使用 FreeRTOS Mutex 保护。
 */

#ifndef MSG_STORE_H
#define MSG_STORE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 单条消息最大内容长度（UTF-8 字节，含 '\0'） */
#define MSG_CONTENT_MAX_LEN  64

/** 环形缓冲区容量（条数） */
#define MSG_STORE_CAPACITY   20

/**
 * 单条传呼机消息
 */
typedef struct {
    uint32_t timestamp;                    /**< 时间戳（Unix 秒，或由上层约定） */
    char     content[MSG_CONTENT_MAX_LEN]; /**< 内容，UTF-8，以 '\0' 结尾 */
    bool     is_read;                      /**< 已读标记 */
} pager_msg_t;

/**
 * 初始化存储：清空缓冲区并创建互斥锁。应在系统启动时调用一次。
 */
void msg_store_init(void);

/**
 * 写入一条新消息（FIFO，满时覆盖最旧）。
 * @param text  UTF-8 字符串，超过 (MSG_CONTENT_MAX_LEN-1) 的部分会被截断
 * @return      true 成功，false 未初始化或 text 为 NULL
 */
bool msg_store_add(const char *text);

/**
 * 按逻辑索引获取消息指针。
 * 逻辑：index 0 = 最新一条，1 = 次新，以此类推。
 * @param index  逻辑索引 [0, msg_store_get_count()-1]
 * @return       指向内部拷贝的指针，只在下一次调用 msg_store_* 前有效；无效索引返回 NULL
 */
pager_msg_t *msg_store_get_by_index(int index);

/**
 * 当前存储的消息条数（0 ~ MSG_STORE_CAPACITY）。
 */
int msg_store_get_count(void);

/**
 * 未读消息条数（is_read 为 false 的数量）。
 */
int msg_store_get_unread_count(void);

/**
 * 将指定逻辑索引的消息标记为已读。
 * @param index 逻辑索引
 * @return      true 成功，false 索引无效
 */
bool msg_store_mark_read(int index);

/**
 * 删除指定逻辑索引的消息（后续条目前移，count 减 1）。
 * @param index 逻辑索引 [0, count-1]
 * @return      true 成功，false 索引无效或未初始化
 */
bool msg_store_remove(int index);

/**
 * 获取并清除「需要刷新消息列表」标志。
 * 当有新消息通过 msg_store_add 写入时置位，主循环在消息页轮询此函数以重绘列表。
 */
bool msg_store_get_and_clear_refresh_flag(void);

#ifdef __cplusplus
}
#endif

#endif /* MSG_STORE_H */
