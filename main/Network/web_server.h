/*
 * web_server.h
 * 传感器数据 Web 仪表盘 / REST API / WebSocket 虚拟手柄 / 网页发消息
 */

#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include "esp_err.h"

/**
 * 启动 Web 服务器。
 * - 提供 GET / → 合并控制台页（监控 + 手柄 + 发消息），访问地址为 http://<IP> 无后缀
 * - 提供 GET /api/status（JSON 实时数据）
 * - 提供 POST /api/pager（接收消息写入设备，支持 JSON {"msg":"..."} 或纯文本 body）
 * - 提供 /ws（WebSocket，低延迟控制小游戏）
 *
 * 如服务器已启动，多次调用是安全的（内部有句柄检查）。
 */
esp_err_t web_server_start(void);

#endif /* WEB_SERVER_H */

