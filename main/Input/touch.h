#ifndef __TOUCH_H__
#define __TOUCH_H__

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

// ================= 引脚定义 =================
#define TP_SPI_HOST     SPI2_HOST  // FSPI
#define TP_PIN_NUM_MISO 38
#define TP_PIN_NUM_MOSI 21
#define TP_PIN_NUM_CLK  47
#define TP_PIN_NUM_CS   39
#define TP_PIN_NUM_IRQ  48

// ================= 状态标志 =================
#define TP_PRES_DOWN 0x80  // 触屏被按下
#define TP_CATH_PRES 0x40  // 按键按下标志

// ================= 控制结构体 =================
typedef struct {
    uint16_t x[5];      // 当前坐标
    uint16_t y[5];
    uint8_t  sta;       // 状态
    
    // 校准参数 (核心)
    float xfac;
    float yfac;
    short xoff;
    short yoff;
} _m_tp_dev;

extern _m_tp_dev tp_dev;

// ================= 页面状态（与 main 共用） =================
typedef enum {
    PAGE_HOME = 0,   /* 第一屏：时间 + 传感器/水平仪/AI回答 三选项 */
    PAGE_SENSORS,    /* 合并：温湿度 + 气压海拔 + 光照 */
    PAGE_LEVEL,      /* 电子水平仪 */
    PAGE_AI_ANSWER,  /* AI 回答列表（照搬消息页布局） */
    PAGE_HOME2,      /* 第二屏：时间 + 4.消息/5.游戏/6.设置，无 BACK 条 */
    PAGE_IMAGE,      /* 第二屏子页：消息（仅网页/App 主动发来的消息） */
    PAGE_SETTINGS,   /* 设置子页（背光等） */
    PAGE_GAME_MENU,  /* 游戏菜单：第1页 Bird/Snake/Tetris，第2页 接水果/打砖块/太空飞船 */
    PAGE_GAME_TILT,  /* 保留，体感子项已并入 GAME_MENU 第二页 */
    PAGE_GAME_BIRD   /* 游戏运行页，由 game_task 负责绘制 */
} page_state_t;

/* current_page、g_user_activity_flag、g_screen_off 已移至 state.h/state.c，需用时请包含 state.h */

// ================= 函数声明 =================
void TP_Init(void);             // 初始化 (带默认参数)
void TP_Scan(uint8_t mode);     // 扫描触摸
void touch_task(void *arg);     // 触摸任务（扫描 + 交互处理）

#endif