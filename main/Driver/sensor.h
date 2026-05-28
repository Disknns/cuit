/*
 * 传感器模块：AHT20 温湿度、BMP280 气压、BH1750 光照
 * 提供初始化与读取，共享数据供 main 与 Web 使用
 */

#ifndef SENSOR_H
#define SENSOR_H

#include <stdint.h>

// 传感器共享数据：main_logic_task 写入，Web Server 读取
typedef struct {
    float temp;      // 环境温度（AHT20）
    float humi;      // 环境湿度（AHT20）
    float press;     // 气压 Pa（BMP280）
    float alt;       // 海拔 m（由气压计算）
    uint16_t lux;    // 光照强度（BH1750）

    // MPU6050: 线加速度（单位：g）
    float accel_x;
    float accel_y;
    float accel_z;

    // MPU6050: 角速度（单位：°/s）
    float gyro_x;
    float gyro_y;
    float gyro_z;
} sensor_shared_data_t;

extern volatile sensor_shared_data_t g_sensor_data;

/** 初始化 I2C 传感器（需已调用 i2cdev_init） */
void sensor_init(void);

/** 读取所有传感器并更新 g_sensor_data */
void sensor_read(void);

#endif /* SENSOR_H */
