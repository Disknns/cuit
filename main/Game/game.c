/*
 * game.c
 * 小游戏模块：当前实现基于 FreeRTOS 独立任务的“飞翔小鸟”和“贪吃蛇”。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_random.h"  /* 引入硬件随机数生成器 */

#include "lcd.h"
#include "touch.h"
#include "state.h"
#include "ui.h"
#include "game.h"
#include "sensor.h"

static const char *TAG_GAME = "GAME_CORE";

/* ------------------------ 常量参数（可按需要微调） ------------------------ */

#define GAME_SCREEN_W      320
#define GAME_SCREEN_H      240

#define BIRD_X             80.0f      /* 小鸟的水平位置保持不变，只改 Y */
#define BIRD_RADIUS        6.0f       /* 小鸟半径（用于碰撞与绘图） */

#define GRAVITY            0.5f       /* 重力加速度（像素/帧²） */
#define FLAP_VELOCITY     -8.0f       /* 拍翅给出的向上速度 */

#define GROUND_HEIGHT      20         /* 底部“地面”高度 */
#define SKY_TOP_LIMIT      10.0f      /* 顶部安全区域 */

#define PIPE_COUNT         3
#define PIPE_WIDTH         30
#define PIPE_SPACING       120        /* 柱子水平间距 */
#define PIPE_SPEED         4          /* 柱子每帧左移像素 */
#define PIPE_GAP_HEIGHT    80         /* 缺口总高度 */

#define FRAME_INTERVAL_MS       30    /* 游戏帧周期（约 33 FPS） */

/* Snake 网格参数 */
#define SNAKE_CELL_SIZE         10
#define SNAKE_GRID_W           (GAME_SCREEN_W / SNAKE_CELL_SIZE)
#define SNAKE_GRID_H           (GAME_SCREEN_H / SNAKE_CELL_SIZE)
#define SNAKE_MAX_LEN          (SNAKE_GRID_W * SNAKE_GRID_H)
#define SNAKE_STEP_INTERVAL_MS 150    /* 贪吃蛇移动节奏（约 6~7 步/秒） */

/* Tetris 参数 */
#define TETRIS_COLS            10     /* 棋盘列数 */
#define TETRIS_ROWS            20     /* 棋盘行数 */
#define TETRIS_CELL_SIZE       11     /* 每个格子的像素大小（11像素，留1像素边框） */
#define TETRIS_BOARD_X         10     /* 棋盘左上角 X 坐标 */
#define TETRIS_BOARD_Y         10     /* 棋盘左上角 Y 坐标 */
#define TETRIS_DROP_INTERVAL_MS 500   /* 自动下落间隔（毫秒） */
#define TETRIS_LOCK_DELAY_MS   500    /* 触底后锁定延迟（毫秒） */

/* 接水果（体感）参数 */
#define CATCH_BASKET_W         60     /* 筐宽 */
#define CATCH_BASKET_H         16     /* 筐高 */
#define CATCH_BASKET_Y         (GAME_SCREEN_H - 24)  /* 筐顶 Y */
#define CATCH_ITEM_SIZE        12     /* 下落物边长（方形） */
#define CATCH_FALL_SPEED       3      /* 每帧下落像素 */
#define CATCH_SPAWN_INTERVAL   40     /* 每 N 帧生成一个 */
#define CATCH_ITEMS_MAX        8      /* 同时存在的下落物数量 */
#define CATCH_ACCEL_TO_VEL     2.5f   /* 加速度→速度系数（每帧 v += accel * 此值） */
#define CATCH_ACCEL_DEADZONE   0.05f  /* |accel| < 此值视为 0 */
#define CATCH_DAMPING          0.92f  /* 每帧速度衰减（<1 即阻尼） */
#define CATCH_V_MAX            14.0f  /* 速度上限（像素/帧） */
#define CATCH_WALL_RESTITUTION 0.4f   /* 撞墙反弹系数（0=停下，0.4=反弹并减幅） */

/* 打砖块（体感）参数：挡板物理复用 CATCH_* 常量 */
#define BRICK_PADDLE_W         64     /* 挡板宽 */
#define BRICK_PADDLE_H         14     /* 挡板高 */
#define BRICK_PADDLE_Y         (GAME_SCREEN_H - 22)  /* 挡板顶 Y */
#define BRICK_BALL_R           4       /* 球半径（用于碰撞与绘制） */
#define BRICK_BALL_VX0         4.0f   /* 球初始 vx */
#define BRICK_BALL_VY0        -5.0f   /* 球初始 vy（向上） */
#define BRICK_BALL_V_MAX       8.0f   /* 球速上限防穿模 */
#define BRICK_ROWS             4      /* 砖块行数 */
#define BRICK_COLS             10     /* 砖块列数 */
#define BRICK_MARGIN_X         8      /* 砖块区左右边距 */
#define BRICK_TOP_Y            24     /* 砖块区顶 Y */
#define BRICK_W                30     /* 单砖宽 */
#define BRICK_H                12     /* 单砖高 */

/* 太空飞船（体感）：卷轴 + 二维单轴移动 */
#define SPACESHIP_SCROLL_SPEED     1.5f   /* 卷轴速度（世界 y/帧） */
#define SPACESHIP_ENEMY_DOWN_SPEED 2.0f   /* 敌机向下速度，使 screen_y 增加、在屏上可见 */
#define SPACESHIP_SHIP_W           12
#define SPACESHIP_SHIP_H           10
#define SPACESHIP_SHIP_X_MIN       10
#define SPACESHIP_SHIP_X_MAX       (GAME_SCREEN_W - 10 - SPACESHIP_SHIP_W)
#define SPACESHIP_SHIP_Y_MIN       60
#define SPACESHIP_SHIP_Y_MAX       (GAME_SCREEN_H - 20 - SPACESHIP_SHIP_H)
#define SPACESHIP_PLAYER_BULLET_V  -8.0f   /* 己弹向上速度（世界 y/帧） */
#define SPACESHIP_ENEMY_BULLET_V   5.0f   /* 敌弹向下速度 */
#define SPACESHIP_ENEMY_MAX        6
#define SPACESHIP_OBSTACLE_MAX     4
#define SPACESHIP_PLAYER_BULLETS_MAX 8
#define SPACESHIP_ENEMY_BULLETS_MAX  10
#define SPACESHIP_ENEMY_W           14
#define SPACESHIP_ENEMY_H           10
#define SPACESHIP_OBSTACLE_W        24
#define SPACESHIP_OBSTACLE_H        16
#define SPACESHIP_BULLET_SIZE       4
#define SPACESHIP_SPAWN_ENEMY_INTERVAL  35
#define SPACESHIP_SPAWN_OBSTACLE_INTERVAL 50
#define SPACESHIP_FIRE_INTERVAL     8     /* 每 N 帧可发一弹（自动连射） */

/* ----------------------------- 状态与任务 ----------------------------- */

typedef enum {
    GAME_PHASE_READY = 0,  /* 初始准备中（可以直接看作 RUNNING） */
    GAME_PHASE_RUNNING,
    GAME_PHASE_OVER
} game_phase_t;

typedef struct {
    float bird_y;
    float bird_v;

    int   pipe_x[PIPE_COUNT];
    int   gap_y[PIPE_COUNT];
    bool  passed[PIPE_COUNT];   /* 是否已经记过分 */

    int   score;
    bool  game_over;
    bool  running;
    game_phase_t phase;
} game_bird_state_t;

typedef enum {
    SNAKE_DIR_UP = 0,
    SNAKE_DIR_DOWN,
    SNAKE_DIR_LEFT,
    SNAKE_DIR_RIGHT,
} snake_dir_t;

typedef struct {
    int x;
    int y;
} snake_cell_t;

typedef struct {
    snake_cell_t body[SNAKE_MAX_LEN];
    int          length;
    int          food_x;
    int          food_y;
    int          score;
    bool         game_over;
    bool         running;
    snake_dir_t  dir;
    snake_dir_t  next_dir;
} snake_state_t;

/* Tetris 方块类型 */
typedef enum {
    TETRIS_PIECE_I = 0,  /* 直线 */
    TETRIS_PIECE_O,      /* 方块 */
    TETRIS_PIECE_T,      /* T型 */
    TETRIS_PIECE_S,      /* S型 */
    TETRIS_PIECE_Z,      /* Z型 */
    TETRIS_PIECE_J,      /* J型 */
    TETRIS_PIECE_L,      /* L型 */
    TETRIS_PIECE_COUNT
} tetris_piece_type_t;

/* 方块形状数据：每个方块有4个旋转状态，每个状态用4个相对坐标表示 */
typedef struct {
    int8_t x;
    int8_t y;
} tetris_cell_t;

/* 7种方块，每种4个旋转状态，每个状态4个格子 */
static const tetris_cell_t tetris_pieces[TETRIS_PIECE_COUNT][4][4] = {
    /* I 型 */
    {{{-1,0}, {0,0}, {1,0}, {2,0}}, {{0,-1}, {0,0}, {0,1}, {0,2}}, {{-1,0}, {0,0}, {1,0}, {2,0}}, {{0,-1}, {0,0}, {0,1}, {0,2}}},
    /* O 型（旋转不变） */
    {{{0,0}, {1,0}, {0,1}, {1,1}}, {{0,0}, {1,0}, {0,1}, {1,1}}, {{0,0}, {1,0}, {0,1}, {1,1}}, {{0,0}, {1,0}, {0,1}, {1,1}}},
    /* T 型 */
    {{{0,0}, {-1,0}, {1,0}, {0,1}}, {{0,0}, {0,-1}, {0,1}, {1,0}}, {{0,0}, {-1,0}, {1,0}, {0,-1}}, {{0,0}, {0,-1}, {0,1}, {-1,0}}},
    /* S 型 */
    {{{0,0}, {1,0}, {0,1}, {-1,1}}, {{0,0}, {0,-1}, {1,0}, {1,1}}, {{0,0}, {1,0}, {0,1}, {-1,1}}, {{0,0}, {0,-1}, {1,0}, {1,1}}},
    /* Z 型 */
    {{{0,0}, {-1,0}, {0,1}, {1,1}}, {{0,0}, {1,-1}, {1,0}, {0,1}}, {{0,0}, {-1,0}, {0,1}, {1,1}}, {{0,0}, {1,-1}, {1,0}, {0,1}}},
    /* J 型 */
    {{{0,0}, {-1,0}, {1,0}, {-1,1}}, {{0,0}, {0,-1}, {0,1}, {1,1}}, {{0,0}, {-1,0}, {1,0}, {1,-1}}, {{0,0}, {0,-1}, {0,1}, {-1,-1}}},
    /* L 型 */
    {{{0,0}, {-1,0}, {1,0}, {1,1}}, {{0,0}, {0,-1}, {0,1}, {1,-1}}, {{0,0}, {-1,0}, {1,0}, {-1,-1}}, {{0,0}, {0,-1}, {0,1}, {-1,1}}},
};

typedef struct {
    uint8_t board[TETRIS_ROWS][TETRIS_COLS];  /* 棋盘：0=空，1-7=已锁定方块类型 */
    tetris_piece_type_t current_piece;         /* 当前方块类型 */
    int8_t piece_x;                            /* 当前方块位置 X */
    int8_t piece_y;                            /* 当前方块位置 Y */
    uint8_t piece_rotation;                    /* 当前旋转状态（0-3） */
    int score;                                 /* 分数 */
    int lines_cleared;                          /* 消除的行数 */
    bool game_over;                             /* 游戏结束标志 */
    bool running;                               /* 运行标志 */
    TickType_t last_drop_tick;                  /* 上次下落时间 */
    TickType_t lock_start_tick;                 /* 触底锁定开始时间 */
    bool is_locking;                            /* 是否正在锁定延迟中 */
} tetris_state_t;

/* 接水果：单个下落物 */
typedef struct {
    int x;          /* 中心或左上 x */
    int y;          /* 左上 y */
    bool active;    /* 是否有效 */
} catch_item_t;

typedef struct {
    float basket_x;             /* 筐中心 x */
    float basket_vx;            /* 筐横向速度（像素/帧），由加速度积分得到 */
    catch_item_t items[CATCH_ITEMS_MAX];
    int score;
    int spawn_counter;          /* 每帧+1，到 CATCH_SPAWN_INTERVAL 生成一个 */
    bool game_over;
    bool running;
} catch_state_t;

/* 打砖块：砖块 0=已击破 1=存活 */
typedef struct {
    float paddle_x;
    float paddle_vx;
    float ball_x, ball_y;
    float ball_vx, ball_vy;
    uint8_t bricks[BRICK_ROWS][BRICK_COLS];
    int score;
    bool game_over;
    bool win;
    bool running;
} breakout_state_t;

/* 太空飞船：敌/障碍/子弹用世界 y，绘制时 screen_y = world_y - scroll_offset */
typedef struct {
    float world_x;
    float world_y;
    bool  active;
    uint8_t invincible;  /* 刚生成后若干帧内不参与子弹碰撞，避免未出现就被击毁 */
} spaceship_enemy_t;

typedef struct {
    float world_x;
    float world_y;
    int   w;
    int   h;
    bool  active;
} spaceship_obstacle_t;

typedef struct {
    float world_x;
    float world_y;
    bool  active;
} spaceship_bullet_t;

typedef struct {
    float scroll_offset;
    float ship_x, ship_y;
    float ship_vx, ship_vy;
    spaceship_enemy_t   enemies[SPACESHIP_ENEMY_MAX];
    spaceship_obstacle_t obstacles[SPACESHIP_OBSTACLE_MAX];
    spaceship_bullet_t  player_bullets[SPACESHIP_PLAYER_BULLETS_MAX];
    spaceship_bullet_t  enemy_bullets[SPACESHIP_ENEMY_BULLETS_MAX];
    int   score;
    int   spawn_enemy_counter;
    int   spawn_obstacle_counter;
    int   fire_cooldown;
    bool  game_over;
    bool  running;
} spaceship_state_t;

static tetris_state_t s_tetris_state;
static catch_state_t  s_catch_state;
static breakout_state_t s_breakout_state;
static spaceship_state_t s_spaceship_state;

static game_bird_state_t s_bird_state;
static snake_state_t     s_snake_state;
static TaskHandle_t      s_game_task_handle = NULL;

/* 当前游戏类型（Bird / Snake / Tetris），由启动函数设置 */
volatile game_type_t g_current_game_type = GAME_TYPE_BIRD;

/* 由 main.c / WebSocket 设置、game_task 读取 */
volatile bool g_game_flap_requested = false;
volatile bool g_game_exit_requested = false;
volatile bool g_snake_turn_left_requested  = false;
volatile bool g_snake_turn_right_requested = false;
volatile bool g_tetris_move_left_requested  = false;
volatile bool g_tetris_move_right_requested = false;
volatile bool g_tetris_rotate_ccw_requested = false;
volatile bool g_tetris_rotate_cw_requested  = false;
volatile bool g_tetris_soft_drop_requested  = false;

/* ------------------------- 远程 WebSocket 控制入口 ------------------------- */

void game_remote_input(game_remote_cmd_t cmd)
{
    /* 为降低延迟，这里不做日志打印，仅设置对应标志位 */
    /* 全局约定：START 在任意游戏中都作为“请求退出” */
    if (cmd == GAME_REMOTE_CMD_START) {
        g_game_exit_requested = true;
        return;
    }

    switch (g_current_game_type) {
        case GAME_TYPE_BIRD:
            /* 简单约定：
             * - ROTATE / UP → 拍翅膀
             * - DOWN        → 退出游戏
             */
            if (cmd == GAME_REMOTE_CMD_ROTATE || cmd == GAME_REMOTE_CMD_UP) {
                g_game_flap_requested = true;
            } else if (cmd == GAME_REMOTE_CMD_DOWN) {
                g_game_exit_requested = true;
            }
            break;

        case GAME_TYPE_SNAKE:
            /* 贪吃蛇：
             * - LEFT  → 左转
             * - RIGHT → 右转
             * 其他指令暂不使用
             */
            if (cmd == GAME_REMOTE_CMD_LEFT) {
                g_snake_turn_left_requested = true;
            } else if (cmd == GAME_REMOTE_CMD_RIGHT) {
                g_snake_turn_right_requested = true;
            }
            break;

        case GAME_TYPE_TETRIS:
            /* 俄罗斯方块：
             * - LEFT   → 左移一格
             * - RIGHT  → 右移一格
             * - ROTATE → 顺时针旋转一次
             * - DOWN   → 软降/加速下落（虚拟手柄长按 S 会持续发送）
             */
            if (cmd == GAME_REMOTE_CMD_LEFT) {
                g_tetris_move_left_requested = true;
            } else if (cmd == GAME_REMOTE_CMD_RIGHT) {
                g_tetris_move_right_requested = true;
            } else if (cmd == GAME_REMOTE_CMD_ROTATE) {
                g_tetris_rotate_cw_requested = true;
            } else if (cmd == GAME_REMOTE_CMD_DOWN) {
                g_tetris_soft_drop_requested = true;
            }
            break;

        case GAME_TYPE_CATCH:
            /* 接水果：仅退出，其余忽略 */
            if (cmd == GAME_REMOTE_CMD_DOWN) {
                g_game_exit_requested = true;
            }
            break;

        case GAME_TYPE_BREAKOUT:
            /* 打砖块：仅退出，其余忽略 */
            if (cmd == GAME_REMOTE_CMD_DOWN) {
                g_game_exit_requested = true;
            }
            break;

        case GAME_TYPE_SPACESHIP:
            if (cmd == GAME_REMOTE_CMD_DOWN) {
                g_game_exit_requested = true;
            }
            break;
    }
}

/* ----------------------------- 内部工具函数 ----------------------------- */

static void game_bird_init_state(void)
{
    memset(&s_bird_state, 0, sizeof(s_bird_state));

    s_bird_state.bird_y = GAME_SCREEN_H / 2.0f;
    s_bird_state.bird_v = 0.0f;
    s_bird_state.score  = 0;
    s_bird_state.game_over = false;
    s_bird_state.running   = true;
    s_bird_state.phase     = GAME_PHASE_RUNNING;

    /* 简单的“伪随机”缺口高度表，避免引入 rand() */
    const int base_gaps[PIPE_COUNT] = { 120, 100, 140 };

    int start_x = GAME_SCREEN_W + 40;
    for (int i = 0; i < PIPE_COUNT; i++) {
        s_bird_state.pipe_x[i] = start_x + i * PIPE_SPACING;
        s_bird_state.gap_y[i]  = base_gaps[i % PIPE_COUNT];
        s_bird_state.passed[i] = false;
    }
}

static void game_bird_draw(const game_bird_state_t *s)
{
    /* 背景：全黑，其余元素统一使用红色 */
    uint16_t bg_color   = BLACK;
    uint16_t obj_color  = RED;

    LCD_Fill(0, 0, GAME_SCREEN_W - 1, GAME_SCREEN_H - 1, bg_color);

    /* 柱子：上下两块红色矩形，中间留出缺口 */
    int gap_half = PIPE_GAP_HEIGHT / 2;
    for (int i = 0; i < PIPE_COUNT; i++) {
        int x1 = s->pipe_x[i];
        int x2 = x1 + PIPE_WIDTH;
        if (x2 < 0 || x1 >= GAME_SCREEN_W) {
            continue; /* 完全在屏幕外就不画 */
        }

        int gap_center = s->gap_y[i];
        int gap_top    = gap_center - gap_half;
        int gap_bottom = gap_center + gap_half;

        if (gap_top < 0) gap_top = 0;
        if (gap_bottom > GAME_SCREEN_H - GROUND_HEIGHT) {
            gap_bottom = GAME_SCREEN_H - GROUND_HEIGHT;
        }

        /* 上柱子 */
        LCD_Fill(x1, 0, x2, gap_top, obj_color);
        /* 下柱子 */
        LCD_Fill(x1, gap_bottom, x2, GAME_SCREEN_H - GROUND_HEIGHT - 1, obj_color);
    }

    /* 小鸟：用一个红色小圆（多条水平线近似） */
    int bird_y = (int)(s->bird_y);
    uint16_t bird_color = obj_color;
    int r = (int)BIRD_RADIUS;
    for (int dy = -r; dy <= r; dy++) {
        int yy = bird_y + dy;
        if (yy < 0 || yy >= GAME_SCREEN_H - GROUND_HEIGHT) continue;
        int dx = r - (dy > 0 ? dy : -dy);
        int x1 = (int)BIRD_X - dx;
        int x2 = (int)BIRD_X + dx;
        if (x2 < 0 || x1 >= GAME_SCREEN_W) continue;
        if (x1 < 0) x1 = 0;
        if (x2 >= GAME_SCREEN_W) x2 = GAME_SCREEN_W - 1;
        LCD_Fill(x1, yy, x2, yy, bird_color);
    }

    /* 分数与状态文本 */
    char buf[32];
    snprintf(buf, sizeof(buf), "Score: %d", s->score);
    LCD_ShowString(8, 8, buf, 16, obj_color, bg_color);

    if (s->game_over) {
        LCD_ShowString(90, 90, "GAME OVER", 16, obj_color, bg_color);
        LCD_ShowString(20, 120, "Long press MIDDLE to exit", 16, obj_color, bg_color);
    }
}

/* ------------------------------- 物理与逻辑 ------------------------------- */

static void game_bird_update(game_bird_state_t *s)
{
    if (!s->running) return;

    if (s->game_over) {
        /* Game Over 状态下不再更新物理，只等待退出标志 */
        return;
    }

    /* 拍翅：由 main.c 将 g_game_flap_requested 置位，这里读取并清零 */
    if (g_game_flap_requested) {
        g_game_flap_requested = false;
        s->bird_v = FLAP_VELOCITY;
    }

    /* 重力与速度、位置更新 */
    s->bird_v += GRAVITY;
    s->bird_y += s->bird_v;

    /* 边界判定：顶端或撞到地面都算 Game Over */
    float bottom_limit = (float)(GAME_SCREEN_H - GROUND_HEIGHT) - BIRD_RADIUS;
    if (s->bird_y < SKY_TOP_LIMIT + BIRD_RADIUS) {
        s->bird_y = SKY_TOP_LIMIT + BIRD_RADIUS;
        s->game_over = true;
    } else if (s->bird_y > bottom_limit) {
        s->bird_y = bottom_limit;
        s->game_over = true;
    }

    /* 柱子移动与重置 */
    int max_x = 0;
    for (int i = 0; i < PIPE_COUNT; i++) {
        s->pipe_x[i] -= PIPE_SPEED;
        if (s->pipe_x[i] > max_x) {
            max_x = s->pipe_x[i];
        }
    }

    int gap_half = PIPE_GAP_HEIGHT / 2;
    int bird_x   = (int)BIRD_X;
    int bird_y   = (int)s->bird_y;

    for (int i = 0; i < PIPE_COUNT; i++) {
        int x1 = s->pipe_x[i];
        int x2 = x1 + PIPE_WIDTH;

        /* 柱子完全离开屏幕左侧：重置到最右侧 */
        if (x2 < 0) {
            s->pipe_x[i] = max_x + PIPE_SPACING;
            max_x = s->pipe_x[i];
            /* 简单“循环”几个预设高度，避免引入随机数 */
            int base_gaps[PIPE_COUNT] = { 120, 90, 150 };
            s->gap_y[i] = base_gaps[(s->score + i) % PIPE_COUNT];
            s->passed[i] = false;
            continue;
        }

        /* 得分：柱子刚好通过小鸟 */
        if (!s->passed[i] && x2 < bird_x) {
            s->passed[i] = true;
            s->score++;
        }

        /* 碰撞检测：小鸟水平范围与当前柱子重叠时，检查竖直方向是否在缺口内 */
        if (bird_x + (int)BIRD_RADIUS > x1 && bird_x - (int)BIRD_RADIUS < x2) {
            int gap_center = s->gap_y[i];
            int gap_top    = gap_center - gap_half;
            int gap_bottom = gap_center + gap_half;
            if (gap_top < 0) gap_top = 0;
            if (gap_bottom > GAME_SCREEN_H - GROUND_HEIGHT) {
                gap_bottom = GAME_SCREEN_H - GROUND_HEIGHT;
            }
            if (bird_y - (int)BIRD_RADIUS < gap_top ||
                bird_y + (int)BIRD_RADIUS > gap_bottom) {
                s->game_over = true;
            }
        }
    }
}

/* ----------------------------- Snake 内部工具与逻辑 ----------------------------- */

static void snake_place_food(snake_state_t *st)
{
    /* 改进后的随机生成逻辑 */
    int grid_w = SNAKE_GRID_W;
    int grid_h = SNAKE_GRID_H;
    int total_cells = grid_w * grid_h;
    
    /* 1. 尝试多次随机投点，大多数情况下能直接找到空位 */
    for (int i = 0; i < 50; i++) {
        uint32_t r = esp_random();
        int fx = r % grid_w;
        int fy = (r / grid_w) % grid_h;
        
        bool collide = false;
        /* 检查是否生成在蛇身上 */
        for (int j = 0; j < st->length; j++) {
            if (st->body[j].x == fx && st->body[j].y == fy) {
                collide = true;
                break;
            }
        }
        
        if (!collide) {
            st->food_x = fx;
            st->food_y = fy;
            return;
        }
    }

    /* 2. 如果蛇身很长导致很难随机投中，则退化为线性扫描
     * 使用随机起点，避免每次都从 (0,0) 开始扫描
     */
    int start_idx = esp_random() % total_cells;
    for (int k = 0; k < total_cells; k++) {
        int idx = (start_idx + k) % total_cells;
        int fx = idx % grid_w;
        int fy = idx / grid_w;
        
        bool collide = false;
        for (int j = 0; j < st->length; j++) {
            if (st->body[j].x == fx && st->body[j].y == fy) {
                collide = true;
                break;
            }
        }
        
        if (!collide) {
            st->food_x = fx;
            st->food_y = fy;
            return;
        }
    }

    /* 理论上不会走到这里（除非全屏被填满） */
    st->food_x = 0;
    st->food_y = 0;
}

static void snake_init_state(void)
{
    memset(&s_snake_state, 0, sizeof(s_snake_state));

    s_snake_state.length = 3;
    int start_x = SNAKE_GRID_W / 2;
    int start_y = SNAKE_GRID_H / 2;
    /* 初始为水平向右的一条蛇 */
    s_snake_state.body[0].x = start_x;
    s_snake_state.body[0].y = start_y;
    s_snake_state.body[1].x = start_x - 1;
    s_snake_state.body[1].y = start_y;
    s_snake_state.body[2].x = start_x - 2;
    s_snake_state.body[2].y = start_y;

    s_snake_state.dir      = SNAKE_DIR_RIGHT;
    s_snake_state.next_dir = SNAKE_DIR_RIGHT;
    s_snake_state.score    = 0;
    s_snake_state.running  = true;
    s_snake_state.game_over= false;

    snake_place_food(&s_snake_state);
}

static void snake_draw(const snake_state_t *st)
{
    uint16_t bg  = BLACK;
    uint16_t col_snake = RED;
    uint16_t col_food  = RED;

    LCD_Fill(0, 0, GAME_SCREEN_W - 1, GAME_SCREEN_H - 1, bg);

    /* 画蛇身 */
    for (int i = 0; i < st->length; i++) {
        int x1 = st->body[i].x * SNAKE_CELL_SIZE;
        int y1 = st->body[i].y * SNAKE_CELL_SIZE;
        int x2 = x1 + SNAKE_CELL_SIZE - 1;
        int y2 = y1 + SNAKE_CELL_SIZE - 1;
        LCD_Fill(x1, y1, x2, y2, col_snake);
    }

    /* 画食物 */
    int fx1 = st->food_x * SNAKE_CELL_SIZE;
    int fy1 = st->food_y * SNAKE_CELL_SIZE;
    int fx2 = fx1 + SNAKE_CELL_SIZE - 1;
    int fy2 = fy1 + SNAKE_CELL_SIZE - 1;
    LCD_Fill(fx1, fy1, fx2, fy2, col_food);

    /* 分数与 Game Over 提示 */
    char buf[32];
    snprintf(buf, sizeof(buf), "Score: %d", st->score);
    LCD_ShowString(8, 8, buf, 16, RED, bg);

    if (st->game_over) {
        LCD_ShowString(90, 90, "GAME OVER", 16, RED, bg);
        LCD_ShowString(20, 120, "Long press MIDDLE to exit", 16, RED, bg);
    }
}

static void snake_update_step(snake_state_t *st)
{
    if (!st->running || st->game_over) return;

    /* 处理转向请求：左右转一格（相对于当前方向），禁止 180 反向 */
    if (g_snake_turn_left_requested || g_snake_turn_right_requested) {
        snake_dir_t dir = st->dir;
        if (g_snake_turn_left_requested) {
            g_snake_turn_left_requested = false;
            switch (dir) {
                case SNAKE_DIR_UP:    dir = SNAKE_DIR_LEFT;  break;
                case SNAKE_DIR_DOWN:  dir = SNAKE_DIR_RIGHT; break;
                case SNAKE_DIR_LEFT:  dir = SNAKE_DIR_DOWN;  break;
                case SNAKE_DIR_RIGHT: dir = SNAKE_DIR_UP;    break;
            }
        }
        if (g_snake_turn_right_requested) {
            g_snake_turn_right_requested = false;
            switch (dir) {
                case SNAKE_DIR_UP:    dir = SNAKE_DIR_RIGHT; break;
                case SNAKE_DIR_DOWN:  dir = SNAKE_DIR_LEFT;  break;
                case SNAKE_DIR_LEFT:  dir = SNAKE_DIR_UP;    break;
                case SNAKE_DIR_RIGHT: dir = SNAKE_DIR_DOWN;  break;
            }
        }
        st->dir = dir;
    }

    /* 移动蛇身：尾到头挪动 */
    for (int i = st->length - 1; i > 0; i--) {
        st->body[i] = st->body[i - 1];
    }

    /* 更新头部网格坐标 */
    snake_cell_t *head = &st->body[0];
    switch (st->dir) {
        case SNAKE_DIR_UP:    head->y -= 1; break;
        case SNAKE_DIR_DOWN:  head->y += 1; break;
        case SNAKE_DIR_LEFT:  head->x -= 1; break;
        case SNAKE_DIR_RIGHT: head->x += 1; break;
    }

    /* 边界检测：撞墙 Game Over */
    if (head->x < 0 || head->x >= SNAKE_GRID_W ||
        head->y < 0 || head->y >= SNAKE_GRID_H) {
        st->game_over = true;
        return;
    }

    /* 自身碰撞 */
    for (int i = 1; i < st->length; i++) {
        if (st->body[i].x == head->x && st->body[i].y == head->y) {
            st->game_over = true;
            return;
        }
    }

    /* 吃到食物 */
    if (head->x == st->food_x && head->y == st->food_y) {
        if (st->length < SNAKE_MAX_LEN) {
            st->body[st->length] = st->body[st->length - 1];
            st->length++;
        }
        st->score++;
        snake_place_food(st);
    }
}

static void snake_update(snake_state_t *st)
{
    static TickType_t last_step_tick = 0;
    TickType_t now = xTaskGetTickCount();

    /* Game Over 状态下：等待玩家按键退出（中键长按） */
    if (st->game_over) {
        if (g_snake_turn_left_requested || g_snake_turn_right_requested) {
            g_snake_turn_left_requested  = false;
            g_snake_turn_right_requested = false;
            g_game_exit_requested        = true;
        }
        return;
    }

    if (last_step_tick == 0) {
        last_step_tick = now;
    }

    if ((now - last_step_tick) * portTICK_PERIOD_MS >= SNAKE_STEP_INTERVAL_MS) {
        last_step_tick = now;
        snake_update_step(st);
    }
}

/* ----------------------------- Tetris 内部工具与逻辑 ----------------------------- */

/* 碰撞检测：检查当前方块在指定位置和旋转状态下是否会碰撞 */
static bool tetris_check_collision(const tetris_state_t *st, int8_t x, int8_t y, uint8_t rotation)
{
    const tetris_cell_t *cells = tetris_pieces[st->current_piece][rotation];
    
    for (int i = 0; i < 4; i++) {
        int8_t bx = x + cells[i].x;
        int8_t by = y + cells[i].y;
        
        /* 边界检测 */
        if (bx < 0 || bx >= TETRIS_COLS || by < 0 || by >= TETRIS_ROWS) {
            return true;  /* 碰撞 */
        }
        
        /* 检查是否与已锁定的方块重叠 */
        if (st->board[by][bx] != 0) {
            return true;  /* 碰撞 */
        }
    }
    
    return false;  /* 无碰撞 */
}

/* 锁定当前方块到棋盘 */
static void tetris_lock_piece(tetris_state_t *st)
{
    const tetris_cell_t *cells = tetris_pieces[st->current_piece][st->piece_rotation];
    
    for (int i = 0; i < 4; i++) {
        int8_t bx = st->piece_x + cells[i].x;
        int8_t by = st->piece_y + cells[i].y;
        
        if (by >= 0 && by < TETRIS_ROWS && bx >= 0 && bx < TETRIS_COLS) {
            st->board[by][bx] = (uint8_t)(st->current_piece + 1);  /* 存储方块类型（1-7） */
        }
    }
}

/* 消行检测与处理 */
static void tetris_clear_lines(tetris_state_t *st)
{
    int lines_to_clear[TETRIS_ROWS];
    int clear_count = 0;
    
    /* 找出需要消除的行 */
    for (int y = TETRIS_ROWS - 1; y >= 0; y--) {
        bool full = true;
        for (int x = 0; x < TETRIS_COLS; x++) {
            if (st->board[y][x] == 0) {
                full = false;
                break;
            }
        }
        if (full) {
            lines_to_clear[clear_count++] = y;
        }
    }
    
    if (clear_count == 0) return;
    
    /* 消除行并下移 */
    for (int i = 0; i < clear_count; i++) {
        int target_y = lines_to_clear[i];
        /* 将上面的行下移 */
        for (int y = target_y; y > 0; y--) {
            for (int x = 0; x < TETRIS_COLS; x++) {
                st->board[y][x] = st->board[y - 1][x];
            }
        }
        /* 清空最顶行 */
        for (int x = 0; x < TETRIS_COLS; x++) {
            st->board[0][x] = 0;
        }
        /* 更新需要消除的行号（因为下移了） */
        for (int j = i + 1; j < clear_count; j++) {
            if (lines_to_clear[j] < target_y) {
                lines_to_clear[j]++;
            }
        }
    }
    
    /* 计分：消除1行=100，2行=300，3行=500，4行=800 */
    int points[] = {0, 100, 300, 500, 800};
    if (clear_count <= 4) {
        st->score += points[clear_count];
    }
    st->lines_cleared += clear_count;
}

/* 生成新方块 */
static void tetris_spawn_piece(tetris_state_t *st)
{
    /* 使用硬件随机数生成器 */
    uint32_t r = esp_random();
    st->current_piece = (tetris_piece_type_t)(r % TETRIS_PIECE_COUNT);
    st->piece_x = TETRIS_COLS / 2 - 1;  /* 居中生成 */
    st->piece_y = 0;
    st->piece_rotation = 0;
    
    /* 检查是否立即碰撞（游戏结束） */
    if (tetris_check_collision(st, st->piece_x, st->piece_y, st->piece_rotation)) {
        st->game_over = true;
    }
}

static void tetris_init_state(void)
{
    memset(&s_tetris_state, 0, sizeof(s_tetris_state));
    
    s_tetris_state.score = 0;
    s_tetris_state.lines_cleared = 0;
    s_tetris_state.game_over = false;
    s_tetris_state.running = true;
    s_tetris_state.is_locking = false;
    s_tetris_state.last_drop_tick = xTaskGetTickCount();
    
    /* 生成第一个方块 */
    tetris_spawn_piece(&s_tetris_state);
}

static void tetris_draw(const tetris_state_t *st)
{
    uint16_t bg = BLACK;
    uint16_t grid_color = RED;     /* 网格线（黑红主题） */
    
    /* 清屏 */
    LCD_Fill(0, 0, GAME_SCREEN_W - 1, GAME_SCREEN_H - 1, bg);
    
    /* 绘制网格边框 */
    int board_pixel_w = TETRIS_COLS * TETRIS_CELL_SIZE;
    int board_pixel_h = TETRIS_ROWS * TETRIS_CELL_SIZE;
    int board_x2 = TETRIS_BOARD_X + board_pixel_w - 1;
    int board_y2 = TETRIS_BOARD_Y + board_pixel_h - 1;
    
    /* 绘制已锁定的方块 */
    for (int y = 0; y < TETRIS_ROWS; y++) {
        for (int x = 0; x < TETRIS_COLS; x++) {
            if (st->board[y][x] != 0) {
                uint16_t color;
                /* 根据方块类型选择颜色 */
                switch (st->board[y][x] - 1) {
                    case TETRIS_PIECE_I: color = RED; break;
                    case TETRIS_PIECE_O: color = RED; break;
                    case TETRIS_PIECE_T: color = RED; break;
                    case TETRIS_PIECE_S: color = RED; break;
                    case TETRIS_PIECE_Z: color = RED; break;
                    case TETRIS_PIECE_J: color = RED; break;
                    case TETRIS_PIECE_L: color = RED; break;
                    default: color = RED; break;
                }
                
                int px1 = TETRIS_BOARD_X + x * TETRIS_CELL_SIZE;
                int py1 = TETRIS_BOARD_Y + y * TETRIS_CELL_SIZE;
                int px2 = px1 + TETRIS_CELL_SIZE - 2;
                int py2 = py1 + TETRIS_CELL_SIZE - 2;
                LCD_Fill(px1, py1, px2, py2, color);
            }
        }
    }
    
    /* 绘制当前活动方块 */
    if (!st->game_over && st->running) {
        uint16_t color;
        switch (st->current_piece) {
            case TETRIS_PIECE_I: color = RED; break;
            case TETRIS_PIECE_O: color = RED; break;
            case TETRIS_PIECE_T: color = RED; break;
            case TETRIS_PIECE_S: color = RED; break;
            case TETRIS_PIECE_Z: color = RED; break;
            case TETRIS_PIECE_J: color = RED; break;
            case TETRIS_PIECE_L: color = RED; break; 
            default: color = RED; break;
        }
        
        const tetris_cell_t *cells = tetris_pieces[st->current_piece][st->piece_rotation];
        for (int i = 0; i < 4; i++) {
            int8_t bx = st->piece_x + cells[i].x;
            int8_t by = st->piece_y + cells[i].y;
            
            if (by >= 0 && by < TETRIS_ROWS && bx >= 0 && bx < TETRIS_COLS) {
                int px1 = TETRIS_BOARD_X + bx * TETRIS_CELL_SIZE;
                int py1 = TETRIS_BOARD_Y + by * TETRIS_CELL_SIZE;
                int px2 = px1 + TETRIS_CELL_SIZE - 2;
                int py2 = py1 + TETRIS_CELL_SIZE - 2;
                LCD_Fill(px1, py1, px2, py2, color);
            }
        }
    }
    
    /* 绘制网格线（可选，用于调试） */
    for (int x = 0; x <= TETRIS_COLS; x++) {
        int px = TETRIS_BOARD_X + x * TETRIS_CELL_SIZE;
        LCD_Fill(px, TETRIS_BOARD_Y, px, board_y2, grid_color);
    }
    for (int y = 0; y <= TETRIS_ROWS; y++) {
        int py = TETRIS_BOARD_Y + y * TETRIS_CELL_SIZE;
        LCD_Fill(TETRIS_BOARD_X, py, board_x2, py, grid_color);
    }
    
    /* 显示分数和行数 */
    char buf[64];
    snprintf(buf, sizeof(buf), "Score: %d", st->score);
    LCD_ShowString(220, 20, buf, 12, RED, bg);
    snprintf(buf, sizeof(buf), "Lines: %d", st->lines_cleared);
    LCD_ShowString(220, 40, buf, 12, RED, bg);
    
    if (st->game_over) {
        LCD_ShowString(80, 100, "GAME OVER", 16, RED, bg);
        LCD_ShowString(20, 130, "Long press MIDDLE to exit", 16, RED, bg);
    }
}

static void tetris_update(tetris_state_t *st)
{
    if (!st->running) return;
    
    /* Game Over 状态下：等待玩家按键退出（中键长按 + 任意旋转/移动一次） */
    if (st->game_over) {
        if (g_tetris_move_left_requested || g_tetris_move_right_requested ||
            g_tetris_rotate_ccw_requested || g_tetris_rotate_cw_requested) {
            g_tetris_move_left_requested = false;
            g_tetris_move_right_requested = false;
            g_tetris_rotate_ccw_requested = false;
            g_tetris_rotate_cw_requested = false;
            g_game_exit_requested = true;
        }
        return;
    }
    
    TickType_t now = xTaskGetTickCount();
    
    /* 处理移动请求 */
    if (g_tetris_move_left_requested) {
        g_tetris_move_left_requested = false;
        if (!tetris_check_collision(st, st->piece_x - 1, st->piece_y, st->piece_rotation)) {
            st->piece_x--;
            st->is_locking = false;  /* 移动重置锁定计时 */
        }
    }
    
    if (g_tetris_move_right_requested) {
        g_tetris_move_right_requested = false;
        if (!tetris_check_collision(st, st->piece_x + 1, st->piece_y, st->piece_rotation)) {
            st->piece_x++;
            st->is_locking = false;  /* 移动重置锁定计时 */
        }
    }
    
    /* 处理旋转请求 */
    if (g_tetris_rotate_ccw_requested) {
        g_tetris_rotate_ccw_requested = false;
        uint8_t new_rot = (st->piece_rotation + 3) % 4;  /* 逆时针 = +3 mod 4 */
        if (!tetris_check_collision(st, st->piece_x, st->piece_y, new_rot)) {
            st->piece_rotation = new_rot;
            st->is_locking = false;  /* 旋转重置锁定计时 */
        }
    }
    
    if (g_tetris_rotate_cw_requested) {
        g_tetris_rotate_cw_requested = false;
        uint8_t new_rot = (st->piece_rotation + 1) % 4;  /* 顺时针 = +1 mod 4 */
        if (!tetris_check_collision(st, st->piece_x, st->piece_y, new_rot)) {
            st->piece_rotation = new_rot;
            st->is_locking = false;  /* 旋转重置锁定计时 */
        }
    }
    
    /* 软降/加速下落（虚拟手柄长按 S 会持续发送 ACT_DOWN） */
    if (g_tetris_soft_drop_requested) {
        g_tetris_soft_drop_requested = false;
        if (!tetris_check_collision(st, st->piece_x, st->piece_y + 1, st->piece_rotation)) {
            st->piece_y++;
            st->last_drop_tick = now;  /* 顺延自动下落节奏 */
            st->is_locking = false;
        } else {
            /* 触底：进入锁定延迟 */
            if (!st->is_locking) {
                st->is_locking = true;
                st->lock_start_tick = now;
            } else if ((now - st->lock_start_tick) * portTICK_PERIOD_MS >= TETRIS_LOCK_DELAY_MS) {
                tetris_lock_piece(st);
                tetris_clear_lines(st);
                tetris_spawn_piece(st);
                st->is_locking = false;
            }
        }
    }
    
    /* 自动下落 */
    if ((now - st->last_drop_tick) * portTICK_PERIOD_MS >= TETRIS_DROP_INTERVAL_MS) {
        st->last_drop_tick = now;
        
        /* 尝试下移 */
        if (!tetris_check_collision(st, st->piece_x, st->piece_y + 1, st->piece_rotation)) {
            st->piece_y++;
            st->is_locking = false;  /* 成功下移，重置锁定计时 */
        } else {
            /* 触底：开始锁定延迟 */
            if (!st->is_locking) {
                st->is_locking = true;
                st->lock_start_tick = now;
            } else {
                /* 锁定延迟时间到，锁定方块 */
                if ((now - st->lock_start_tick) * portTICK_PERIOD_MS >= TETRIS_LOCK_DELAY_MS) {
                    tetris_lock_piece(st);
                    tetris_clear_lines(st);
                    tetris_spawn_piece(st);
                    st->is_locking = false;
                }
            }
        }
    }
}

/* ----------------------------- 接水果（体感） ----------------------------- */

static void catch_fruit_init_state(void)
{
    memset(&s_catch_state, 0, sizeof(s_catch_state));
    s_catch_state.basket_x   = (float)(GAME_SCREEN_W / 2);
    s_catch_state.basket_vx  = 0.0f;
    s_catch_state.score      = 0;
    s_catch_state.spawn_counter = 0;
    s_catch_state.game_over  = false;
    s_catch_state.running    = true;
    for (int i = 0; i < CATCH_ITEMS_MAX; i++) {
        s_catch_state.items[i].active = false;
    }
}

static void catch_fruit_update(catch_state_t *st)
{
    if (st->game_over) {
        return;
    }

    /* 筐：加速度→速度→位置，带阻尼，撞墙反弹或停下 */
    float ax = g_sensor_data.accel_y;
    if (ax > -CATCH_ACCEL_DEADZONE && ax < CATCH_ACCEL_DEADZONE) {
        ax = 0.0f;
    }
    if (ax > 1.0f) { ax = 1.0f; }
    if (ax < -1.0f) { ax = -1.0f; }

    st->basket_vx += ax * CATCH_ACCEL_TO_VEL;
    st->basket_vx *= CATCH_DAMPING;
    if (st->basket_vx > CATCH_V_MAX) { st->basket_vx = CATCH_V_MAX; }
    if (st->basket_vx < -CATCH_V_MAX) { st->basket_vx = -CATCH_V_MAX; }

    float half_w = (float)(CATCH_BASKET_W / 2);
    st->basket_x += st->basket_vx;

    if (st->basket_x - half_w < 0.0f) {
        st->basket_x = half_w;
        st->basket_vx = -st->basket_vx * CATCH_WALL_RESTITUTION;
    }
    if (st->basket_x + half_w > (float)GAME_SCREEN_W) {
        st->basket_x = (float)GAME_SCREEN_W - half_w;
        st->basket_vx = -st->basket_vx * CATCH_WALL_RESTITUTION;
    }

    /* 生成新下落物 */
    st->spawn_counter++;
    if (st->spawn_counter >= CATCH_SPAWN_INTERVAL) {
        st->spawn_counter = 0;
        for (int i = 0; i < CATCH_ITEMS_MAX; i++) {
            if (!st->items[i].active) {
                st->items[i].active = true;
                st->items[i].x = 10 + (esp_random() % (GAME_SCREEN_W - 20 - CATCH_ITEM_SIZE));
                st->items[i].y = 0;
                break;
            }
        }
    }

    /* 更新每个下落物 */
    int basket_left  = (int)(st->basket_x - (float)(CATCH_BASKET_W / 2));
    int basket_right = basket_left + CATCH_BASKET_W;
    int basket_top   = CATCH_BASKET_Y;
    int basket_bot  = CATCH_BASKET_Y + CATCH_BASKET_H;

    for (int i = 0; i < CATCH_ITEMS_MAX; i++) {
        if (!st->items[i].active) continue;
        st->items[i].y += CATCH_FALL_SPEED;

        int item_left  = st->items[i].x;
        int item_right = st->items[i].x + CATCH_ITEM_SIZE;
        int item_bot   = st->items[i].y + CATCH_ITEM_SIZE;

        /* 与筐 AABB 重叠则接住 */
        if (item_bot >= basket_top && st->items[i].y <= basket_bot &&
            item_right >= basket_left && item_left <= basket_right) {
            st->score++;
            st->items[i].active = false;
            continue;
        }
        /* 漏接：出屏底部 */
        if (st->items[i].y >= GAME_SCREEN_H) {
            st->items[i].active = false;
            st->game_over = true;
        }
    }
}

static void catch_fruit_draw(const catch_state_t *st)
{
    uint16_t bg = LCD_BLACK;
    uint16_t basket_color = LCD_RED;
    uint16_t item_color  = LCD_RED;

    LCD_Fill(0, 0, GAME_SCREEN_W - 1, GAME_SCREEN_H - 1, bg);

    /* 筐 */
    int bx1 = (int)(st->basket_x - (float)(CATCH_BASKET_W / 2));
    if (bx1 < 0) { bx1 = 0; }
    int bx2 = bx1 + CATCH_BASKET_W - 1;
    if (bx2 >= GAME_SCREEN_W) { bx2 = GAME_SCREEN_W - 1; }
    LCD_Fill(bx1, CATCH_BASKET_Y, bx2, CATCH_BASKET_Y + CATCH_BASKET_H - 1, basket_color);

    /* 下落物 */
    for (int i = 0; i < CATCH_ITEMS_MAX; i++) {
        if (!st->items[i].active) continue;
        int x1 = st->items[i].x;
        int y1 = st->items[i].y;
        int x2 = x1 + CATCH_ITEM_SIZE - 1;
        int y2 = y1 + CATCH_ITEM_SIZE - 1;
        if (x2 >= GAME_SCREEN_W) { x2 = GAME_SCREEN_W - 1; }
        if (y2 >= GAME_SCREEN_H) { y2 = GAME_SCREEN_H - 1; }
        if (x1 < 0) { x1 = 0; }
        if (y1 < 0) { y1 = 0; }
        LCD_Fill(x1, y1, x2, y2, item_color);
    }

    /* 分数 */
    char buf[16];
    snprintf(buf, sizeof(buf), "Score:%d", st->score);
    LCD_ShowString(8, 8, buf, 16, LCD_WHITE, bg);

    if (st->game_over) {
        LCD_ShowString(90, 100, "GAME OVER", 16, LCD_WHITE, bg);
        snprintf(buf, sizeof(buf), "%d", st->score);
        LCD_ShowString(140, 120, buf, 16, LCD_WHITE, bg);
    }
}

/* ----------------------------- 打砖块（体感） ----------------------------- */

static void breakout_init_state(void)
{
    memset(&s_breakout_state, 0, sizeof(s_breakout_state));
    s_breakout_state.paddle_x  = (float)(GAME_SCREEN_W / 2);
    s_breakout_state.paddle_vx = 0.0f;
    s_breakout_state.ball_x   = (float)(GAME_SCREEN_W / 2);
    s_breakout_state.ball_y   = (float)(BRICK_PADDLE_Y - BRICK_BALL_R * 4);
    s_breakout_state.ball_vx  = BRICK_BALL_VX0;
    s_breakout_state.ball_vy  = BRICK_BALL_VY0;
    s_breakout_state.score    = 0;
    s_breakout_state.game_over = false;
    s_breakout_state.win      = false;
    s_breakout_state.running  = true;
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            s_breakout_state.bricks[r][c] = 1;
        }
    }
}

static void breakout_update(breakout_state_t *st)
{
    if (st->game_over || st->win) {
        return;
    }

    /* 挡板：与接水果相同，加速度→速度→位置，阻尼，撞墙反弹 */
    float ax = g_sensor_data.accel_y;
    if (ax > -CATCH_ACCEL_DEADZONE && ax < CATCH_ACCEL_DEADZONE) {
        ax = 0.0f;
    }
    if (ax > 1.0f) { ax = 1.0f; }
    if (ax < -1.0f) { ax = -1.0f; }
    st->paddle_vx += ax * CATCH_ACCEL_TO_VEL;
    st->paddle_vx *= CATCH_DAMPING;
    if (st->paddle_vx > CATCH_V_MAX) { st->paddle_vx = CATCH_V_MAX; }
    if (st->paddle_vx < -CATCH_V_MAX) { st->paddle_vx = -CATCH_V_MAX; }
    float half_w = (float)(BRICK_PADDLE_W / 2);
    st->paddle_x += st->paddle_vx;
    if (st->paddle_x - half_w < 0.0f) {
        st->paddle_x = half_w;
        st->paddle_vx = -st->paddle_vx * CATCH_WALL_RESTITUTION;
    }
    if (st->paddle_x + half_w > (float)GAME_SCREEN_W) {
        st->paddle_x = (float)GAME_SCREEN_W - half_w;
        st->paddle_vx = -st->paddle_vx * CATCH_WALL_RESTITUTION;
    }

    /* 球位移 */
    st->ball_x += st->ball_vx;
    st->ball_y += st->ball_vy;
    if (st->ball_vx > BRICK_BALL_V_MAX) { st->ball_vx = BRICK_BALL_V_MAX; }
    if (st->ball_vx < -BRICK_BALL_V_MAX) { st->ball_vx = -BRICK_BALL_V_MAX; }
    if (st->ball_vy > BRICK_BALL_V_MAX) { st->ball_vy = BRICK_BALL_V_MAX; }
    if (st->ball_vy < -BRICK_BALL_V_MAX) { st->ball_vy = -BRICK_BALL_V_MAX; }

    int ball_left   = (int)(st->ball_x - BRICK_BALL_R);
    int ball_right  = (int)(st->ball_x + BRICK_BALL_R);
    int ball_top    = (int)(st->ball_y - BRICK_BALL_R);
    int ball_bottom = (int)(st->ball_y + BRICK_BALL_R);

    /* 左墙 / 右墙 */
    if (ball_left < 0) {
        st->ball_x = (float)BRICK_BALL_R;
        st->ball_vx = -st->ball_vx;
    }
    if (ball_right >= GAME_SCREEN_W) {
        st->ball_x = (float)(GAME_SCREEN_W - 1 - BRICK_BALL_R);
        st->ball_vx = -st->ball_vx;
    }
    /* 顶墙 */
    if (ball_top < 0) {
        st->ball_y = (float)BRICK_BALL_R;
        st->ball_vy = -st->ball_vy;
    }

    /* 挡板碰撞：球向下且与挡板 AABB 重叠 */
    int pad_left  = (int)(st->paddle_x - half_w);
    int pad_right = pad_left + BRICK_PADDLE_W;
    int pad_top   = BRICK_PADDLE_Y;
    int pad_bot   = BRICK_PADDLE_Y + BRICK_PADDLE_H;
    if (st->ball_vy > 0 && ball_bottom >= pad_top && ball_top <= pad_bot &&
        ball_right >= pad_left && ball_left <= pad_right) {
        st->ball_y = (float)(pad_top - BRICK_BALL_R);
        st->ball_vy = -st->ball_vy;
        if (st->ball_vy < -BRICK_BALL_V_MAX) { st->ball_vy = -BRICK_BALL_V_MAX; }
    }

    /* 砖块碰撞 */
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            if (st->bricks[r][c] == 0) continue;
            int bx = BRICK_MARGIN_X + c * BRICK_W;
            int by = BRICK_TOP_Y + r * BRICK_H;
            int br = bx + BRICK_W - 1;
            int bb = by + BRICK_H - 1;
            if (ball_right >= bx && ball_left <= br && ball_bottom >= by && ball_top <= bb) {
                st->bricks[r][c] = 0;
                st->score += 10;
                /* 简单反弹：根据球心相对砖块中心决定反转 vx 或 vy */
                float cx = (float)(bx + BRICK_W / 2);
                float cy = (float)(by + BRICK_H / 2);
                float dx = st->ball_x - cx;
                float dy = st->ball_y - cy;
                if (dx * dx > dy * dy) {
                    st->ball_vx = -st->ball_vx;
                } else {
                    st->ball_vy = -st->ball_vy;
                }
                goto next_ball_frame;
            }
        }
    }

    /* 落底 */
    if (st->ball_y - BRICK_BALL_R > (float)GAME_SCREEN_H) {
        st->game_over = true;
    }

    /* 检查是否全部击破 */
    {
        int count = 0;
        for (int r = 0; r < BRICK_ROWS; r++) {
            for (int c = 0; c < BRICK_COLS; c++) {
                if (st->bricks[r][c]) count++;
            }
        }
        if (count == 0) {
            st->win = true;
        }
    }
next_ball_frame:
    (void)0;
}

static void breakout_draw(const breakout_state_t *st)
{
    uint16_t bg = LCD_BLACK;
    uint16_t paddle_color = LCD_RED;
    uint16_t ball_color   = LCD_WHITE;
    uint16_t brick_color  = LCD_GREEN;

    LCD_Fill(0, 0, GAME_SCREEN_W - 1, GAME_SCREEN_H - 1, bg);

    /* 挡板 */
    int px1 = (int)(st->paddle_x - (float)(BRICK_PADDLE_W / 2));
    if (px1 < 0) { px1 = 0; }
    int px2 = px1 + BRICK_PADDLE_W - 1;
    if (px2 >= GAME_SCREEN_W) { px2 = GAME_SCREEN_W - 1; }
    LCD_Fill(px1, BRICK_PADDLE_Y, px2, BRICK_PADDLE_Y + BRICK_PADDLE_H - 1, paddle_color);

    /* 球（小矩形近似圆） */
    int bx1 = (int)(st->ball_x - BRICK_BALL_R);
    int by1 = (int)(st->ball_y - BRICK_BALL_R);
    int bx2 = (int)(st->ball_x + BRICK_BALL_R);
    int by2 = (int)(st->ball_y + BRICK_BALL_R);
    if (bx1 < 0) { bx1 = 0; }
    if (by1 < 0) { by1 = 0; }
    if (bx2 >= GAME_SCREEN_W) { bx2 = GAME_SCREEN_W - 1; }
    if (by2 >= GAME_SCREEN_H) { by2 = GAME_SCREEN_H - 1; }
    LCD_Fill(bx1, by1, bx2, by2, ball_color);

    /* 砖块 */
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            if (st->bricks[r][c] == 0) continue;
            int x1 = BRICK_MARGIN_X + c * BRICK_W;
            int y1 = BRICK_TOP_Y + r * BRICK_H;
            int x2 = x1 + BRICK_W - 1;
            int y2 = y1 + BRICK_H - 1;
            LCD_Fill(x1, y1, x2, y2, brick_color);
        }
    }

    char buf[16];
    snprintf(buf, sizeof(buf), "Score:%d", st->score);
    LCD_ShowString(8, 8, buf, 16, LCD_WHITE, bg);

    if (st->game_over) {
        LCD_ShowString(90, 100, "GAME OVER", 16, LCD_WHITE, bg);
        snprintf(buf, sizeof(buf), "%d", st->score);
        LCD_ShowString(140, 120, buf, 16, LCD_WHITE, bg);
    } else if (st->win) {
        LCD_ShowString(120, 100, "WIN", 16, LCD_WHITE, bg);
        snprintf(buf, sizeof(buf), "%d", st->score);
        LCD_ShowString(140, 120, buf, 16, LCD_WHITE, bg);
    }
}

/* ----------------------------- 太空飞船（体感） ----------------------------- */

static void spaceship_init_state(void)
{
    memset(&s_spaceship_state, 0, sizeof(s_spaceship_state));
    s_spaceship_state.scroll_offset = 0.0f;
    s_spaceship_state.ship_x = (float)(GAME_SCREEN_W / 2 - SPACESHIP_SHIP_W / 2);
    s_spaceship_state.ship_y = (float)((SPACESHIP_SHIP_Y_MIN + SPACESHIP_SHIP_Y_MAX) / 2);
    s_spaceship_state.ship_vx = 0.0f;
    s_spaceship_state.ship_vy = 0.0f;
    s_spaceship_state.score = 0;
    s_spaceship_state.game_over = false;
    s_spaceship_state.running = true;
    for (int i = 0; i < SPACESHIP_ENEMY_MAX; i++) s_spaceship_state.enemies[i].active = false;
    for (int i = 0; i < SPACESHIP_OBSTACLE_MAX; i++) s_spaceship_state.obstacles[i].active = false;
    for (int i = 0; i < SPACESHIP_PLAYER_BULLETS_MAX; i++) s_spaceship_state.player_bullets[i].active = false;
    for (int i = 0; i < SPACESHIP_ENEMY_BULLETS_MAX; i++) s_spaceship_state.enemy_bullets[i].active = false;
}

static void spaceship_update(spaceship_state_t *st)
{
    if (st->game_over) return;

    st->scroll_offset += SPACESHIP_SCROLL_SPEED;

    /* 玩家：二维单轴移动，不能斜走；竖直由 accel_z 控制且方向取反 */
    float ax = -g_sensor_data.accel_z;
    float ay = g_sensor_data.accel_y;
    if (ax > -CATCH_ACCEL_DEADZONE && ax < CATCH_ACCEL_DEADZONE) { ax = 0.0f; }
    if (ay > -CATCH_ACCEL_DEADZONE && ay < CATCH_ACCEL_DEADZONE) { ay = 0.0f; }
    if (ax > 1.0f) { ax = 1.0f; }
    if (ax < -1.0f) { ax = -1.0f; }
    if (ay > 1.0f) { ay = 1.0f; }
    if (ay < -1.0f) { ay = -1.0f; }

    if (ay * ay >= ax * ax) {
        st->ship_vx += ay * CATCH_ACCEL_TO_VEL;
    } else {
        st->ship_vy += ax * CATCH_ACCEL_TO_VEL;
    }
    st->ship_vx *= CATCH_DAMPING;
    st->ship_vy *= CATCH_DAMPING;
    if (st->ship_vx > CATCH_V_MAX) { st->ship_vx = CATCH_V_MAX; }
    if (st->ship_vx < -CATCH_V_MAX) { st->ship_vx = -CATCH_V_MAX; }
    if (st->ship_vy > CATCH_V_MAX) { st->ship_vy = CATCH_V_MAX; }
    if (st->ship_vy < -CATCH_V_MAX) { st->ship_vy = -CATCH_V_MAX; }
    st->ship_x += st->ship_vx;
    st->ship_y += st->ship_vy;
    if (st->ship_x < (float)SPACESHIP_SHIP_X_MIN) { st->ship_x = (float)SPACESHIP_SHIP_X_MIN; }
    if (st->ship_x > (float)SPACESHIP_SHIP_X_MAX) { st->ship_x = (float)SPACESHIP_SHIP_X_MAX; }
    if (st->ship_y < (float)SPACESHIP_SHIP_Y_MIN) { st->ship_y = (float)SPACESHIP_SHIP_Y_MIN; }
    if (st->ship_y > (float)SPACESHIP_SHIP_Y_MAX) { st->ship_y = (float)SPACESHIP_SHIP_Y_MAX; }

    /* 自动连射 */
    st->fire_cooldown--;
    if (st->fire_cooldown <= 0) {
        st->fire_cooldown = SPACESHIP_FIRE_INTERVAL;
        for (int i = 0; i < SPACESHIP_PLAYER_BULLETS_MAX; i++) {
            if (!st->player_bullets[i].active) {
                st->player_bullets[i].active = true;
                st->player_bullets[i].world_x = st->ship_x + (float)(SPACESHIP_SHIP_W / 2) - (float)(SPACESHIP_BULLET_SIZE / 2);
                st->player_bullets[i].world_y = st->scroll_offset + st->ship_y;
                break;
            }
        }
    }

    /* 生成敌人 */
    st->spawn_enemy_counter++;
    if (st->spawn_enemy_counter >= SPACESHIP_SPAWN_ENEMY_INTERVAL) {
        st->spawn_enemy_counter = 0;
        for (int i = 0; i < SPACESHIP_ENEMY_MAX; i++) {
            if (!st->enemies[i].active) {
                st->enemies[i].active = true;
                st->enemies[i].world_x = (float)(20 + (esp_random() % (GAME_SCREEN_W - 40 - SPACESHIP_ENEMY_W)));
                st->enemies[i].world_y = st->scroll_offset;  /* 从屏幕顶进入 */
                st->enemies[i].invincible = 8;  /* 前 8 帧无敌，避免刚出现就被子弹击毁 */
                break;
            }
        }
    }

    /* 生成障碍 */
    st->spawn_obstacle_counter++;
    if (st->spawn_obstacle_counter >= SPACESHIP_SPAWN_OBSTACLE_INTERVAL) {
        st->spawn_obstacle_counter = 0;
        for (int i = 0; i < SPACESHIP_OBSTACLE_MAX; i++) {
            if (!st->obstacles[i].active) {
                st->obstacles[i].active = true;
                st->obstacles[i].w = SPACESHIP_OBSTACLE_W;
                st->obstacles[i].h = SPACESHIP_OBSTACLE_H;
                st->obstacles[i].world_x = (float)(20 + (esp_random() % (GAME_SCREEN_W - 40 - SPACESHIP_OBSTACLE_W)));
                st->obstacles[i].world_y = st->scroll_offset;
                break;
            }
        }
    }

    float so = st->scroll_offset;
    int ship_l = (int)st->ship_x, ship_r = ship_l + SPACESHIP_SHIP_W;
    int ship_t = (int)st->ship_y, ship_b = ship_t + SPACESHIP_SHIP_H;

    /* 己方子弹：向上，与敌人/障碍碰撞 */
    for (int i = 0; i < SPACESHIP_PLAYER_BULLETS_MAX; i++) {
        if (!st->player_bullets[i].active) continue;
        st->player_bullets[i].world_y += SPACESHIP_PLAYER_BULLET_V;
        float by = st->player_bullets[i].world_y - so;
        if (by < -SPACESHIP_BULLET_SIZE) {
            st->player_bullets[i].active = false;
            continue;
        }
        int bl = (int)st->player_bullets[i].world_x, br = bl + SPACESHIP_BULLET_SIZE;
        int bt = (int)by, bb = bt + SPACESHIP_BULLET_SIZE;
        for (int e = 0; e < SPACESHIP_ENEMY_MAX; e++) {
            if (!st->enemies[e].active) continue;
            if (st->enemies[e].invincible > 0) continue;  /* 无敌帧内不参与子弹碰撞 */
            float ey = st->enemies[e].world_y - so;
            if (ey > (float)GAME_SCREEN_H) continue;
            int el = (int)st->enemies[e].world_x, er = el + SPACESHIP_ENEMY_W;
            int et = (int)ey, eb = et + SPACESHIP_ENEMY_H;
            if (br >= el && bl <= er && bb >= et && bt <= eb) {
                st->enemies[e].active = false;
                st->player_bullets[i].active = false;
                st->score += 20;
                goto next_pb;
            }
        }
        for (int o = 0; o < SPACESHIP_OBSTACLE_MAX; o++) {
            if (!st->obstacles[o].active) continue;
            float oy = st->obstacles[o].world_y - so;
            if (oy > (float)GAME_SCREEN_H) continue;
            int ol = (int)st->obstacles[o].world_x, or_ = ol + st->obstacles[o].w;
            int ot = (int)oy, ob = ot + st->obstacles[o].h;
            if (br >= ol && bl <= or_ && bb >= ot && bt <= ob) {
                st->obstacles[o].active = false;
                st->player_bullets[i].active = false;
                st->score += 15;
                goto next_pb;
            }
        }
next_pb:
        (void)0;
    }

    /* 敌人：world_y 每帧增加，在屏幕上向下移动；出屏底移除；部分发射敌弹 */
    for (int e = 0; e < SPACESHIP_ENEMY_MAX; e++) {
        if (!st->enemies[e].active) continue;
        if (st->enemies[e].invincible > 0) { st->enemies[e].invincible--; }
        st->enemies[e].world_y += SPACESHIP_SCROLL_SPEED + SPACESHIP_ENEMY_DOWN_SPEED;  /* 向下移动，保持可见 */
        float ey = st->enemies[e].world_y - so;
        if (ey > (float)GAME_SCREEN_H) {
            st->enemies[e].active = false;
            continue;
        }
        int el = (int)st->enemies[e].world_x, er = el + SPACESHIP_ENEMY_W;
        int et = (int)ey, eb = et + SPACESHIP_ENEMY_H;
        if (ship_r >= el && ship_l <= er && ship_b >= et && ship_t <= eb) {
            st->game_over = true;
        }
        if ((esp_random() % 30) == 0) {
            for (int b = 0; b < SPACESHIP_ENEMY_BULLETS_MAX; b++) {
                if (!st->enemy_bullets[b].active) {
                    st->enemy_bullets[b].active = true;
                    st->enemy_bullets[b].world_x = st->enemies[e].world_x + (float)(SPACESHIP_ENEMY_W / 2) - (float)(SPACESHIP_BULLET_SIZE / 2);
                    st->enemy_bullets[b].world_y = st->enemies[e].world_y + (float)SPACESHIP_ENEMY_H;
                    break;
                }
            }
        }
    }

    /* 障碍：与玩家碰撞 */
    for (int o = 0; o < SPACESHIP_OBSTACLE_MAX; o++) {
        if (!st->obstacles[o].active) continue;
        float oy = st->obstacles[o].world_y - so;
        if (oy < -(float)st->obstacles[o].h) {
            st->obstacles[o].active = false;
            continue;
        }
        int ol = (int)st->obstacles[o].world_x, or_ = ol + st->obstacles[o].w;
        int ot = (int)oy, ob = ot + st->obstacles[o].h;
        if (ship_r >= ol && ship_l <= or_ && ship_b >= ot && ship_t <= ob) {
            st->game_over = true;
        }
    }

    /* 敌方子弹：向下，与玩家碰撞 */
    for (int i = 0; i < SPACESHIP_ENEMY_BULLETS_MAX; i++) {
        if (!st->enemy_bullets[i].active) continue;
        st->enemy_bullets[i].world_y += SPACESHIP_ENEMY_BULLET_V;
        float by = st->enemy_bullets[i].world_y - so;
        if (by > (float)GAME_SCREEN_H) {
            st->enemy_bullets[i].active = false;
            continue;
        }
        int bl = (int)st->enemy_bullets[i].world_x, br = bl + SPACESHIP_BULLET_SIZE;
        int bt = (int)by, bb = bt + SPACESHIP_BULLET_SIZE;
        if (ship_r >= bl && ship_l <= br && ship_b >= bt && ship_t <= bb) {
            st->enemy_bullets[i].active = false;
            st->game_over = true;
        }
    }
}

static void spaceship_draw(const spaceship_state_t *st)
{
    uint16_t bg = LCD_BLACK;
    uint16_t ship_color = LCD_GREEN;
    uint16_t enemy_color = LCD_RED;
    uint16_t obstacle_color = LCD_YELLOW;
    uint16_t pbullet_color = LCD_WHITE;
    uint16_t ebullet_color = LCD_RED;

    LCD_Fill(0, 0, GAME_SCREEN_W - 1, GAME_SCREEN_H - 1, bg);

    float so = st->scroll_offset;

    /* 敌人 */
    for (int i = 0; i < SPACESHIP_ENEMY_MAX; i++) {
        if (!st->enemies[i].active) continue;
        int sy = (int)(st->enemies[i].world_y - so);
        if (sy < -SPACESHIP_ENEMY_H || sy >= GAME_SCREEN_H) continue;
        int sx = (int)st->enemies[i].world_x;
        LCD_Fill(sx, sy, sx + SPACESHIP_ENEMY_W - 1, sy + SPACESHIP_ENEMY_H - 1, enemy_color);
    }

    /* 障碍 */
    for (int i = 0; i < SPACESHIP_OBSTACLE_MAX; i++) {
        if (!st->obstacles[i].active) continue;
        int sy = (int)(st->obstacles[i].world_y - so);
        if (sy < -st->obstacles[i].h || sy >= GAME_SCREEN_H) continue;
        int sx = (int)st->obstacles[i].world_x;
        LCD_Fill(sx, sy, sx + st->obstacles[i].w - 1, sy + st->obstacles[i].h - 1, obstacle_color);
    }

    /* 己方子弹 */
    for (int i = 0; i < SPACESHIP_PLAYER_BULLETS_MAX; i++) {
        if (!st->player_bullets[i].active) continue;
        int sy = (int)(st->player_bullets[i].world_y - so);
        if (sy < -SPACESHIP_BULLET_SIZE || sy >= GAME_SCREEN_H) continue;
        int sx = (int)st->player_bullets[i].world_x;
        LCD_Fill(sx, sy, sx + SPACESHIP_BULLET_SIZE - 1, sy + SPACESHIP_BULLET_SIZE - 1, pbullet_color);
    }

    /* 敌方子弹 */
    for (int i = 0; i < SPACESHIP_ENEMY_BULLETS_MAX; i++) {
        if (!st->enemy_bullets[i].active) continue;
        int sy = (int)(st->enemy_bullets[i].world_y - so);
        if (sy < -SPACESHIP_BULLET_SIZE || sy >= GAME_SCREEN_H) continue;
        int sx = (int)st->enemy_bullets[i].world_x;
        LCD_Fill(sx, sy, sx + SPACESHIP_BULLET_SIZE - 1, sy + SPACESHIP_BULLET_SIZE - 1, ebullet_color);
    }

    /* 己方飞船（屏幕坐标） */
    int px = (int)st->ship_x, py = (int)st->ship_y;
    LCD_Fill(px, py, px + SPACESHIP_SHIP_W - 1, py + SPACESHIP_SHIP_H - 1, ship_color);

    char buf[16];
    snprintf(buf, sizeof(buf), "Score:%d", st->score);
    LCD_ShowString(8, 8, buf, 16, LCD_WHITE, bg);

    if (st->game_over) {
        LCD_ShowString(90, 100, "GAME OVER", 16, LCD_WHITE, bg);
        snprintf(buf, sizeof(buf), "%d", st->score);
        LCD_ShowString(140, 120, buf, 16, LCD_WHITE, bg);
    }
}

/* ----------------------------- 任务与对外接口 ----------------------------- */

static void game_task(void *arg)
{
    ESP_LOGI(TAG_GAME, "Game task started, type=%d", (int)g_current_game_type);

    lcd_set_backlight_percent(100);

    /* 启动时先强制绘制一帧，避免上一页面残影 */
    if (g_current_game_type == GAME_TYPE_BIRD) {
        game_bird_draw(&s_bird_state);
    } else if (g_current_game_type == GAME_TYPE_SNAKE) {
        snake_draw(&s_snake_state);
    } else if (g_current_game_type == GAME_TYPE_TETRIS) {
        tetris_draw(&s_tetris_state);
    } else if (g_current_game_type == GAME_TYPE_CATCH) {
        catch_fruit_draw(&s_catch_state);
    } else if (g_current_game_type == GAME_TYPE_BREAKOUT) {
        breakout_draw(&s_breakout_state);
    } else if (g_current_game_type == GAME_TYPE_SPACESHIP) {
        spaceship_draw(&s_spaceship_state);
    }

    while (1) {
        if (g_game_exit_requested) {
            ESP_LOGI(TAG_GAME, "Exit requested, stopping game");
            break;
        }
        if (g_current_game_type == GAME_TYPE_BIRD) {
            game_bird_update(&s_bird_state);
            game_bird_draw(&s_bird_state);
        } else if (g_current_game_type == GAME_TYPE_SNAKE) {
            snake_update(&s_snake_state);
            snake_draw(&s_snake_state);
        } else if (g_current_game_type == GAME_TYPE_TETRIS) {
            tetris_update(&s_tetris_state);
            tetris_draw(&s_tetris_state);
        } else if (g_current_game_type == GAME_TYPE_CATCH) {
            catch_fruit_update(&s_catch_state);
            catch_fruit_draw(&s_catch_state);
        } else if (g_current_game_type == GAME_TYPE_BREAKOUT) {
            breakout_update(&s_breakout_state);
            breakout_draw(&s_breakout_state);
        } else if (g_current_game_type == GAME_TYPE_SPACESHIP) {
            spaceship_update(&s_spaceship_state);
            spaceship_draw(&s_spaceship_state);
        }

        vTaskDelay(pdMS_TO_TICKS(FRAME_INTERVAL_MS));
    }

    /* 退出：切回游戏菜单页面 */
    s_bird_state.running = false;
    s_bird_state.phase   = GAME_PHASE_OVER;

    g_game_flap_requested = false;
    g_game_exit_requested = false;
    g_snake_turn_left_requested = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    current_page = PAGE_GAME_MENU;
    if (g_current_game_type == GAME_TYPE_CATCH) {
        game_cursor = 3;
    } else if (g_current_game_type == GAME_TYPE_BREAKOUT) {
        game_cursor = 4;
    } else if (g_current_game_type == GAME_TYPE_SPACESHIP) {
        game_cursor = 5;
    } else {
        game_cursor = 0;
    }

    ESP_LOGI(TAG_GAME, "Game task exiting");
    s_game_task_handle = NULL;
    vTaskDelete(NULL);
}

esp_err_t game_start_flappy_bird(void)
{
    if (s_game_task_handle != NULL) {
        ESP_LOGW(TAG_GAME, "game already running");
        return ESP_ERR_INVALID_STATE;
    }

    g_current_game_type      = GAME_TYPE_BIRD;
    game_bird_init_state();
    g_game_flap_requested    = false;
    g_game_exit_requested    = false;
    g_snake_turn_left_requested  = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    BaseType_t ret = xTaskCreate(
        game_task,
        "game_bird",
        4096,
        NULL,
        6,
        &s_game_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG_GAME, "create game task failed");
        s_game_task_handle = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t game_start_snake(void)
{
    if (s_game_task_handle != NULL) {
        ESP_LOGW(TAG_GAME, "game already running");
        return ESP_ERR_INVALID_STATE;
    }

    g_current_game_type      = GAME_TYPE_SNAKE;
    snake_init_state();
    g_game_flap_requested    = false;
    g_game_exit_requested    = false;
    g_snake_turn_left_requested  = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    BaseType_t ret = xTaskCreate(
        game_task,
        "game_snake",
        4096,
        NULL,
        6,
        &s_game_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG_GAME, "create snake task failed");
        s_game_task_handle = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t game_start_tetris(void)
{
    if (s_game_task_handle != NULL) {
        ESP_LOGW(TAG_GAME, "game already running");
        return ESP_ERR_INVALID_STATE;
    }

    g_current_game_type      = GAME_TYPE_TETRIS;
    tetris_init_state();
    g_game_flap_requested    = false;
    g_game_exit_requested    = false;
    g_snake_turn_left_requested  = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    BaseType_t ret = xTaskCreate(
        game_task,
        "game_tetris",
        4096,
        NULL,
        6,
        &s_game_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG_GAME, "create tetris task failed");
        s_game_task_handle = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t game_start_catch_fruit(void)
{
    if (s_game_task_handle != NULL) {
        ESP_LOGW(TAG_GAME, "game already running");
        return ESP_ERR_INVALID_STATE;
    }

    g_current_game_type      = GAME_TYPE_CATCH;
    catch_fruit_init_state();
    g_game_flap_requested    = false;
    g_game_exit_requested    = false;
    g_snake_turn_left_requested  = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    BaseType_t ret = xTaskCreate(
        game_task,
        "game_catch",
        4096,
        NULL,
        6,
        &s_game_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG_GAME, "create catch_fruit task failed");
        s_game_task_handle = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t game_start_breakout(void)
{
    if (s_game_task_handle != NULL) {
        ESP_LOGW(TAG_GAME, "game already running");
        return ESP_ERR_INVALID_STATE;
    }

    g_current_game_type      = GAME_TYPE_BREAKOUT;
    breakout_init_state();
    g_game_flap_requested    = false;
    g_game_exit_requested    = false;
    g_snake_turn_left_requested  = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    BaseType_t ret = xTaskCreate(
        game_task,
        "game_breakout",
        4096,
        NULL,
        6,
        &s_game_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG_GAME, "create breakout task failed");
        s_game_task_handle = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t game_start_spaceship(void)
{
    if (s_game_task_handle != NULL) {
        ESP_LOGW(TAG_GAME, "game already running");
        return ESP_ERR_INVALID_STATE;
    }

    g_current_game_type      = GAME_TYPE_SPACESHIP;
    spaceship_init_state();
    g_game_flap_requested    = false;
    g_game_exit_requested    = false;
    g_snake_turn_left_requested  = false;
    g_snake_turn_right_requested = false;
    g_tetris_move_left_requested = false;
    g_tetris_move_right_requested = false;
    g_tetris_rotate_ccw_requested = false;
    g_tetris_rotate_cw_requested = false;

    BaseType_t ret = xTaskCreate(
        game_task,
        "game_spaceship",
        4096,
        NULL,
        6,
        &s_game_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG_GAME, "create spaceship task failed");
        s_game_task_handle = NULL;
        return ESP_FAIL;
    }

    return ESP_OK;
}

void game_stop(void)
{
    /* 简单实现：由外部设置退出标志，task 自己安全退出 */
    g_game_exit_requested = true;
}


