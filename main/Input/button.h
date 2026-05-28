/*
 * button.h
 * 三键扫描任务与 GPIO 定义声明。
 */

#ifndef BUTTON_H
#define BUTTON_H

#ifdef __cplusplus
extern "C" {
#endif

/** 按键扫描任务入口，供 xTaskCreate 使用 */
void button_task(void *arg);

#ifdef __cplusplus
}
#endif

#endif /* BUTTON_H */
