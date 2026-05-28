/*
 * WiFi、SNTP、Web Server 模块
 */

#ifndef WIFI_H
#define WIFI_H

#include "freertos/event_groups.h"

#define WIFI_CONNECTED_BIT BIT0

/** 初始化并启动 WiFi STA */
void wifi_init_sta(void);

/** 初始化 SNTP 对时 */
void initialize_sntp(void);

/** 启动 HTTP 服务器（环境监测页面） */
void start_webserver(void);

/** 获取 WiFi 事件组，供 main 等待连接 */
EventGroupHandle_t wifi_get_event_group(void);

#endif /* WIFI_H */
