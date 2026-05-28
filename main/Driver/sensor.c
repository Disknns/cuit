/*
 * 传感器模块实现
 */

#include <stdbool.h>
#include <math.h>
#include "sensor.h"
#include "i2cdev.h"
#include "aht.h"
#include "bmp280.h"
#include "bh1750.h"
#include "mpu6050.h"
#include "esp_log.h"
#include "esp_timer.h"

#define I2C_SDA_GPIO    4
#define I2C_SCL_GPIO    5

volatile sensor_shared_data_t g_sensor_data = {0};

static aht_t aht_dev;
static bmp280_t bmp_dev;
static bmp280_params_t bmp_params;
static i2c_dev_t bh1750_dev;
static mpu6050_dev_t mpu_dev;
static bool initialized = false;
static const char *TAG_SENSOR = "SENSOR";

void sensor_init(void)
{
    if (initialized) return;

    bmp280_init_default_params(&bmp_params);
    aht_init_desc(&aht_dev, 0x38, 0, I2C_SDA_GPIO, I2C_SCL_GPIO);
    aht_init(&aht_dev);
    bmp280_init_desc(&bmp_dev, 0x77, 0, I2C_SDA_GPIO, I2C_SCL_GPIO);
    bmp280_init(&bmp_dev, &bmp_params);
    bh1750_init_desc(&bh1750_dev, 0x23, 0, I2C_SDA_GPIO, I2C_SCL_GPIO);
    bh1750_setup(&bh1750_dev, BH1750_MODE_CONTINUOUS, BH1750_RES_HIGH);

    // MPU6050：I2C 地址通常为 0x68（AD0 接地）
    if (mpu6050_init_desc(&mpu_dev, MPU6050_I2C_ADDRESS_LOW, 0, I2C_SDA_GPIO, I2C_SCL_GPIO) != ESP_OK ||
        mpu6050_init(&mpu_dev) != ESP_OK) {
        ESP_LOGE(TAG_SENSOR, "MPU6050 init failed");
    } else {
        ESP_LOGI(TAG_SENSOR, "MPU6050 init OK");
    }

    initialized = true;
}

void sensor_read(void)
{
    float t = 0, h = 0, p = 0, dum1, dum2;

    // 环境类传感器
    aht_get_data(&aht_dev, &t, &h);
    bmp280_read_float(&bmp_dev, &dum1, &p, &dum2);
    float alt = 44330.0f * (1.0f - powf(p / 101325.0f, 0.1903f));
    uint16_t lux = 0;
    bh1750_read(&bh1750_dev, &lux);

    g_sensor_data.temp = t;
    g_sensor_data.humi = h;
    g_sensor_data.press = p;
    g_sensor_data.alt = alt;
    g_sensor_data.lux = lux;

    // MPU6050：读取加速度与角速度
    mpu6050_acceleration_t accel = {0};
    mpu6050_rotation_t gyro = {0};
    if (mpu6050_get_motion(&mpu_dev, &accel, &gyro) == ESP_OK)
    {
        g_sensor_data.accel_x = accel.x;
        g_sensor_data.accel_y = accel.y;
        g_sensor_data.accel_z = accel.z;

        g_sensor_data.gyro_x = gyro.x;
        g_sensor_data.gyro_y = gyro.y;
        g_sensor_data.gyro_z = gyro.z;
    }
}
