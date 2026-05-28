/*
 * game.h
 * 简单小游戏接口定义，目前主要为“Flappy Bird”预留入口。
 * 具体实现放在 game.c 中，由主逻辑在合适的时候创建任务或调用状态机。
 */

#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/* 游戏类型：当前已支持 Flappy Bird、Snake、Tetris、接水果、打砖块（体感） */
typedef enum {
    GAME_TYPE_BIRD = 0,
    GAME_TYPE_SNAKE,
    GAME_TYPE_TETRIS,
    GAME_TYPE_CATCH,    /* 接水果：筐由 accel 控制 */
    GAME_TYPE_BREAKOUT, /* 打砖块：挡板由 accel 控制 */
    GAME_TYPE_SPACESHIP,/* 太空飞船：二维单轴移动 + 卷轴 */
} game_type_t;

/* 当前正在运行的游戏类型，由 game.c 维护，main 只读判断用 */
extern volatile game_type_t g_current_game_type;

/* 由 main 侧设置的简单按键事件标志，供 game_task 读取并消费（Bird & Snake 共用） */
extern volatile bool g_game_flap_requested;   /* 一次拍翅请求（ENTER 短按） */
extern volatile bool g_game_exit_requested;   /* 请求退出游戏（SELECT） */

/* Snake 专用转向标志：由 main.c 置位，game_task 读取并消费 */
extern volatile bool g_snake_turn_left_requested;
extern volatile bool g_snake_turn_right_requested;

/* Tetris 专用控制标志：由 main.c 置位，game_task 读取并消费 */
extern volatile bool g_tetris_move_left_requested;      /* 左移（SELECT 短按） */
extern volatile bool g_tetris_move_right_requested;    /* 右移（ENTER 短按） */
extern volatile bool g_tetris_rotate_ccw_requested;   /* 逆时针旋转（SELECT 长按） */
extern volatile bool g_tetris_rotate_cw_requested;    /* 顺时针旋转（ENTER 长按） */
extern volatile bool g_tetris_soft_drop_requested;    /* 软降/加速下落（虚拟手柄长按 S） */

/* 远程（WebSocket）控制命令：简化为方向 + 旋转 + 启动 */
typedef enum {
    GAME_REMOTE_CMD_UP = 0,
    GAME_REMOTE_CMD_DOWN,
    GAME_REMOTE_CMD_LEFT,
    GAME_REMOTE_CMD_RIGHT,
    GAME_REMOTE_CMD_ROTATE,
    GAME_REMOTE_CMD_START,
} game_remote_cmd_t;

/**
 * WebSocket 虚拟手柄入口：
 * - 收到远程指令后，由 web_server 调用本函数。
 * - 内部根据 g_current_game_type 映射到各个游戏的控制标志位。
 */
void game_remote_input(game_remote_cmd_t cmd);

/* 启动 Flappy Bird 游戏：初始化状态并创建 game_task */
esp_err_t game_start_flappy_bird(void);

/* 启动 Snake 游戏：初始化 Snake 状态并创建共用的 game_task */
esp_err_t game_start_snake(void);

/* 启动 Tetris 游戏：初始化 Tetris 状态并创建共用的 game_task */
esp_err_t game_start_tetris(void);

/* 启动接水果游戏（体感）：筐由 accel 控制，退出后返回体感小游戏页 */
esp_err_t game_start_catch_fruit(void);

/* 启动打砖块游戏（体感）：挡板由 accel 控制，退出后返回体感小游戏页 */
esp_err_t game_start_breakout(void);

/* 启动太空飞船游戏（体感）：二维单轴移动、卷轴、敌机与子弹，退出后返回体感小游戏页 */
esp_err_t game_start_spaceship(void);

/* 请求停止当前游戏任务（内部通过 g_game_exit_requested 标志实现） */
void game_stop(void);

#endif /* GAME_H */

