#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * 初始化 MAX98357 I2S 输出与音频任务。
 * - DIN/BCLK/LRC 引脚在 audio.c 内部固定配置（可按需改成 Kconfig/宏）。
 */
bool audio_init(void);

/** 播放一次按键“咔哒/滴”反馈音（非阻塞）。 */
void audio_play_click(void);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_H */

