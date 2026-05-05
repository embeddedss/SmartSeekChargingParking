#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f4xx_hal.h"

/* DHT11(AHT20) I2C 地址（7位地址） */
#define DHT11_I2C_ADDR          0x38        /* AHT20 7位I2C地址 */
#define DHT11_I2C_ADDR_WRITE    (DHT11_I2C_ADDR << 1)      /* 写地址 0x70 */
#define DHT11_I2C_ADDR_READ     ((DHT11_I2C_ADDR << 1) | 1) /* 读地址 0x71 */

/* 引脚定义（使用 I2C1：PB6=SCL, PB7=SDA） */
#define DHT11_I2C               I2C1
#define DHT11_I2C_CLK_ENABLE()  __HAL_RCC_I2C1_CLK_ENABLE()
#define DHT11_I2C_GPIO_CLK_ENABLE() __HAL_RCC_GPIOB_CLK_ENABLE()
#define DHT11_I2C_SCL_PIN       GPIO_PIN_6
#define DHT11_I2C_SDA_PIN       GPIO_PIN_7
#define DHT11_I2C_GPIO_PORT     GPIOB
#define DHT11_I2C_SCL_AF        GPIO_AF4_I2C1
#define DHT11_I2C_SDA_AF        GPIO_AF4_I2C1

/* 命令定义 */
#define DHT11_CMD_INIT          0xBE        /* 初始化命令 */
#define DHT11_CMD_TRIGGER       0xAC        /* 触发测量命令 */
#define DHT11_CMD_STATUS        0x71        /* 读取状态字命令 */
#define DHT11_CMD_SOFTRESET     0xBA        /* 软复位命令 */

/* 寄存器地址 */
#define DHT11_REG_CALIB_1       0x1B        /* 校准寄存器1 */
#define DHT11_REG_CALIB_2       0x1C        /* 校准寄存器2 */
#define DHT11_REG_CALIB_3       0x1E        /* 校准寄存器3 */

/* DHT11 数据读取状态 */
#define DHT11_OK                0
#define DHT11_TIMEOUT           1
#define DHT11_ERROR             2
#define DHT11_CRC_ERROR         3

/* 外部变量声明 */
extern I2C_HandleTypeDef g_dht11_i2c_handler;

/* 函数声明 */
void DHT11_Init(void);                              /* 初始化DHT11（I2C1） */
uint8_t DHT11_Read_Data(float *temp, float *humi);  /* 读取温湿度数据 */
uint8_t DHT11_Read_Status(uint8_t *status);         /* 读取状态字 */
uint8_t DHT11_SoftReset(void);                      /* 软复位 */

#endif
