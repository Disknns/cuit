/*
 * udp_discovery.h
 * UDP 设备发现：监听 3333 端口，收到 "WHO_IS_ESP32?" 后向来源 IP 回复 "IAM_ESP32"
 * 供 App 通过 UDP 广播自动发现本机 IP。
 */

#ifndef UDP_DISCOVERY_H
#define UDP_DISCOVERY_H

/**
 * 启动 UDP 发现服务（创建独立任务，绑定 3333 端口）。
 * 应在 WiFi 已连接、网络就绪后调用（如 main.c 中 start_webserver() 之后）。
 */
void udp_discovery_start(void);

#endif /* UDP_DISCOVERY_H */
