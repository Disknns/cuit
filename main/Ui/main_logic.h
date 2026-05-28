/*
 * main_logic.h
 * 主 UI 逻辑任务：息屏/唤醒、按键分派、页面切换、传感器与 UI 调度。
 */

#ifndef MAIN_LOGIC_H
#define MAIN_LOGIC_H

#ifdef __cplusplus
extern "C" {
#endif

/** 主逻辑任务入口，供 xTaskCreate 使用 */
void main_logic_task(void *pvParameters);

#ifdef __cplusplus
}
#endif

#endif /* MAIN_LOGIC_H */
