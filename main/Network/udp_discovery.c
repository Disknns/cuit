/*
 * udp_discovery.c
 * UDP 设备发现：绑定 3333，收到 WHO_IS_ESP32? 后向来源 IP 回复 IAM_ESP32
 */

#include <string.h>
#include <errno.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "lwip/err.h"
#include "lwip/sockets.h"

#include "udp_discovery.h"

static const char *TAG = "UDP_DISCOVERY";

#define DISCOVERY_PORT       3333
#define DISCOVERY_MAGIC       "WHO_IS_ESP32?"
#define DISCOVERY_REPLY      "IAM_ESP32"
#define RECV_BUF_SIZE        128
#define DISCOVERY_TASK_STACK  4096
#define DISCOVERY_TASK_PRIO   5

static void udp_discovery_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket create failed: errno %d", errno);
        return;
    }

    struct sockaddr_in bind_addr;
    memset(&bind_addr, 0, sizeof(bind_addr));
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_addr.sin_port = htons(DISCOVERY_PORT);

    int err = bind(sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr));
    if (err != 0) {
        ESP_LOGE(TAG, "bind failed: errno %d", errno);
        close(sock);
        return;
    }
    ESP_LOGI(TAG, "UDP discovery listening on port %d", DISCOVERY_PORT);

    char recv_buf[RECV_BUF_SIZE];
    struct sockaddr_in from_addr;
    socklen_t from_len = sizeof(from_addr);

    while (1) {
        int len = recvfrom(sock, recv_buf, sizeof(recv_buf) - 1, 0,
                           (struct sockaddr *)&from_addr, &from_len);
        if (len <= 0) {
            if (len < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                ESP_LOGW(TAG, "recvfrom errno %d", errno);
            }
            continue;
        }
        recv_buf[len] = '\0';

        if (strstr(recv_buf, DISCOVERY_MAGIC) == NULL) {
            continue;
        }

        int send_len = sendto(sock, DISCOVERY_REPLY, strlen(DISCOVERY_REPLY), 0,
                              (struct sockaddr *)&from_addr, from_len);
        if (send_len < 0) {
            ESP_LOGW(TAG, "sendto failed: errno %d", errno);
        } else {
            char from_ip[16];
            inet_ntop(AF_INET, &from_addr.sin_addr, from_ip, sizeof(from_ip));
            ESP_LOGI(TAG, "Replied to %s for discovery", from_ip);
        }
    }
}

void udp_discovery_start(void)
{
    xTaskCreate(udp_discovery_task, "udp_disc", DISCOVERY_TASK_STACK, NULL,
                DISCOVERY_TASK_PRIO, NULL);
}
