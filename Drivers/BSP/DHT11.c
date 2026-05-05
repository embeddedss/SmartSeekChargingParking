#include "DHT11.h"
#include "./SYSTEM/delay/delay.h"
#include "./SYSTEM/usart/usart.h"
#include "FreeRTOS.h"
#include "task.h"

/* DHT11(AHT20) I2C 句柄 */
I2C_HandleTypeDef g_dht11_i2c_handler;

/* CRC8 校验表（多项式：x^8 + x^5 + x^4 + 1） */
static const uint8_t s_crc8_table[256] = {
    0x00, 0x31, 0x62, 0x53, 0xC4, 0xF5, 0xA6, 0x97, 0xB9, 0x88, 0xDB, 0xEA,
    0x7D, 0x4C, 0x1F, 0x2E, 0x43, 0x72, 0x21, 0x10, 0x87, 0xB6, 0xE5, 0xD4,
    0xFA, 0xCB, 0x98, 0xA9, 0x3E, 0x0F, 0x5C, 0x6D, 0x86, 0xB7, 0xE4, 0xD5,
    0x42, 0x73, 0x20, 0x11, 0x3F, 0x0E, 0x5D, 0x6C, 0xFB, 0xCA, 0x99, 0xA8,
    0xC5, 0xF4, 0xA7, 0x96, 0x01, 0x30, 0x63, 0x52, 0x7C, 0x4D, 0x1E, 0x2F,
    0xB8, 0x89, 0xDA, 0xEB, 0x3D, 0x0C, 0x5F, 0x6E, 0xF9, 0xC8, 0x9B, 0xAA,
    0x84, 0xB5, 0xE6, 0xD7, 0x40, 0x71, 0x22, 0x13, 0x7E, 0x4F, 0x1C, 0x2D,
    0xBA, 0x8B, 0xD8, 0xE9, 0xC7, 0xF6, 0xA5, 0x94, 0x03, 0x32, 0x61, 0x50,
    0xBB, 0x8A, 0xD9, 0xE8, 0x7F, 0x4E, 0x1D, 0x2C, 0x02, 0x33, 0x60, 0x51,
    0xC6, 0xF7, 0xA4, 0x95, 0xF8, 0xC9, 0x9A, 0xAB, 0x3C, 0x0D, 0x5E, 0x6F,
    0x41, 0x70, 0x23, 0x12, 0x85, 0xB4, 0xE7, 0xD6, 0x7A, 0x4B, 0x18, 0x29,
    0xBE, 0x8F, 0xDC, 0xED, 0xC3, 0xF2, 0xA1, 0x90, 0x07, 0x36, 0x65, 0x54,
    0x39, 0x08, 0x5B, 0x6A, 0xFD, 0xCC, 0x9F, 0xAE, 0x80, 0xB1, 0xE2, 0xD3,
    0x44, 0x75, 0x26, 0x17, 0xFC, 0xCD, 0x9E, 0xAF, 0x38, 0x09, 0x5A, 0x6B,
    0x45, 0x74, 0x27, 0x16, 0x81, 0xB0, 0xE3, 0xD2, 0xBF, 0x8E, 0xDD, 0xEC,
    0x7B, 0x4A, 0x19, 0x28, 0x06, 0x37, 0x64, 0x55, 0xC2, 0xF3, 0xA0, 0x91,
    0x47, 0x76, 0x25, 0x14, 0x83, 0xB2, 0xE1, 0xD0, 0xFE, 0xCF, 0x9C, 0xAD,
    0x3A, 0x0B, 0x58, 0x69, 0x04, 0x35, 0x66, 0x57, 0xC0, 0xF1, 0xA2, 0x93,
    0xBD, 0x8C, 0xDF, 0xEE, 0x79, 0x48, 0x1B, 0x2A, 0xC1, 0xF0, 0xA3, 0x92,
    0x05, 0x34, 0x67, 0x56, 0x78, 0x49, 0x1A, 0x2B, 0xBC, 0x8D, 0xDE, 0xEF,
    0x82, 0xB3, 0xE0, 0xD1, 0x46, 0x77, 0x24, 0x15, 0x3B, 0x0A, 0x59, 0x68,
    0xFF, 0xCE, 0x9D, 0xAC
};

/**
 * @brief       计算 CRC8 校验
 * @param       data: 数据指针
 * @param       len: 数据长度
 * @retval      CRC8 校验值
 */
static uint8_t DHT11_CRC8(uint8_t *data, uint8_t len)
{
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < len; i++)
    {
        crc = s_crc8_table[crc ^ data[i]];
    }
    return crc;
}

/**
 * @brief       DHT11 I2C MSP 初始化回调函数
 * @note        被 HAL_I2C_Init() 调用，配置 GPIO 和时钟
 * @param       hi2c: I2C 句柄指针
 * @retval      无
 */
void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c)
{
    GPIO_InitTypeDef gpio_init_struct = {0};

    if (hi2c->Instance == DHT11_I2C)
    {
        /* 使能 GPIOB 和 I2C1 时钟 */
        DHT11_I2C_GPIO_CLK_ENABLE();
        DHT11_I2C_CLK_ENABLE();

        /* 配置 PB6(SCL) 和 PB7(SDA) 为开漏复用功能 */
        gpio_init_struct.Pin = DHT11_I2C_SCL_PIN | DHT11_I2C_SDA_PIN;
        gpio_init_struct.Mode = GPIO_MODE_AF_OD;        /* 开漏输出 */
        gpio_init_struct.Pull = GPIO_PULLUP;            /* 上拉 */
        gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
        gpio_init_struct.Alternate = DHT11_I2C_SCL_AF;  /* AF4: I2C1 */
        HAL_GPIO_Init(DHT11_I2C_GPIO_PORT, &gpio_init_struct);
    }
}

/**
 * @brief       初始化 DHT11(AHT20)（使用 I2C1，PB6=SCL，PB7=SDA）
 * @note        上电等待 ≥100ms，检查校准状态，必要时初始化校准寄存器
 * @param       无
 * @retval      无
 */
void DHT11_Init(void)
{
    uint8_t status = 0;
    uint8_t buf[3];

    /* I2C1 初始化配置 */
    g_dht11_i2c_handler.Instance = DHT11_I2C;
    g_dht11_i2c_handler.Init.ClockSpeed = 100000;               /* 标准模式 100KHz */
    g_dht11_i2c_handler.Init.DutyCycle = I2C_DUTYCYCLE_2;
    g_dht11_i2c_handler.Init.OwnAddress1 = 0;
    g_dht11_i2c_handler.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    g_dht11_i2c_handler.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    g_dht11_i2c_handler.Init.OwnAddress2 = 0;
    g_dht11_i2c_handler.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    g_dht11_i2c_handler.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&g_dht11_i2c_handler);

    /* 上电后等待不少于 100ms */
    HAL_Delay(100);

    /* 读取状态字（0x71 是读地址，直接读即可） */
    if (HAL_I2C_Master_Receive(&g_dht11_i2c_handler, DHT11_I2C_ADDR_READ, &status, 1, 100) != HAL_OK)
    {
        printf("DHT11 read status failed!\r\n");
        return;
    }

    printf("DHT11 status: 0x%02X\r\n", status);

    /* 检查校准状态：status & 0x18 是否等于 0x18 */
    if ((status & 0x18) != 0x18)
    {
        printf("DHT11 not right(0x%02X)，doing ready...\r\n", status);

        /* 发送 0xBE 初始化命令，参数 0x08, 0x00 */
        buf[0] = 0xBE;
        buf[1] = 0x08;
        buf[2] = 0x00;
        if (HAL_I2C_Master_Transmit(&g_dht11_i2c_handler, DHT11_I2C_ADDR_WRITE, buf, 3, 100) != HAL_OK)
        {
            printf("DHT11 init cmd send failed!\r\n");
            return;
        }
        vTaskDelay(10);

        printf("DHT11 calibration register failed\r\n");
    }
    else
    {
        printf("DHT11 had calibration\r\n");
    }
}

/**
 * @brief       读取 DHT11 状态字
 * @param       status: 状态字指针
 * @retval      DHT11_OK: 成功, 其他: 失败
 */
uint8_t DHT11_Read_Status(uint8_t *status)
{
    /* 0x71 就是读地址，直接读即可，不需要先写命令字节 */
    if (HAL_I2C_Master_Receive(&g_dht11_i2c_handler, DHT11_I2C_ADDR_READ, status, 1, 100) != HAL_OK)
    {
        return DHT11_ERROR;
    }

    return DHT11_OK;
}

/**
 * @brief       软复位 DHT11
 * @param       无
 * @retval      DHT11_OK: 成功, 其他: 失败
 */
uint8_t DHT11_SoftReset(void)
{
    uint8_t cmd = DHT11_CMD_SOFTRESET;

    if (HAL_I2C_Master_Transmit(&g_dht11_i2c_handler, DHT11_I2C_ADDR_WRITE, &cmd, 1, 100) != HAL_OK)
    {
        return DHT11_ERROR;
    }

    vTaskDelay(20);  /* 等待复位完成 */
    return DHT11_OK;
}

/**
 * @brief       读取 DHT11(AHT20) 温湿度数据
 * @note        按照 AHT20 协议：
 *              1. 发送 0xAC 触发测量（参数 0x33, 0x00）
 *              2. 等待 80ms
 *              3. 读取 7 字节（状态+6字节数据+CRC）
 *              4. 计算温湿度
 * @param       temp: 温度值指针（单位：℃）
 * @param       humi: 湿度值指针（单位：%RH）
 * @retval      DHT11_OK: 成功, 其他: 失败
 */
uint8_t DHT11_Read_Data(float *temp, float *humi)
{
    uint8_t buf[3];
    uint8_t data[7];    /* 状态(1) + 数据(5) + CRC(1) */
    uint8_t status;
    uint32_t raw_humi, raw_temp;
    uint16_t timeout;

    /* 1. 发送 0xAC 触发测量命令，参数 0x33, 0x00 */
    buf[0] = DHT11_CMD_TRIGGER;
    buf[1] = 0x33;
    buf[2] = 0x00;
    if (HAL_I2C_Master_Transmit(&g_dht11_i2c_handler, DHT11_I2C_ADDR_WRITE, buf, 3, 100) != HAL_OK)
    {
        return DHT11_ERROR;
    }

    /* 2. 等待 80ms 待测量完成 */
    vTaskDelay(80);

    /* 3. 轮询检查状态字 Bit[7]=0 表示测量完成 */
    timeout = 0;
    do
    {
        if (DHT11_Read_Status(&status) != DHT11_OK)
        {
            return DHT11_ERROR;
        }
        if ((status & 0x80) == 0)
        {
            break;  /* 测量完成 */
        }
        vTaskDelay(5);
        timeout++;
    } while (timeout < 20);  /* 最多等待 100ms */

    if (timeout >= 20)
    {
        return DHT11_TIMEOUT;   /* 测量超时 */
    }

    /* 4. 读取 7 个字节
     *    data[0] = 状态字节
     *    data[1..5] = 温湿度原始数据（20位湿度 + 20位温度）
     *    data[6] = CRC8
     */
    if (HAL_I2C_Master_Receive(&g_dht11_i2c_handler, DHT11_I2C_ADDR_READ, data, 7, 100) != HAL_OK)
    {
        return DHT11_ERROR;
    }

#if 0   /* 调试用，取消注释可查看原始数据 */
    printf("DHT11 raw: ");
    for (int i = 0; i < 7; i++) printf("%02X ", data[i]);
    printf("\r\n");
#endif

    /* CRC 校验（对 data[0..5] 共6字节进行CRC） */
    if (DHT11_CRC8(data, 6) != data[6])
    {
        return DHT11_CRC_ERROR; /* CRC 校验失败 */
    }

    /* 5. 计算温湿度值
     *    data[0]     = 状态字节
     *    data[1]     = 湿度[19:12]
     *    data[2]     = 湿度[11:4]
     *    data[3]     = 湿度[3:0] + 温度[19:16]
     *    data[4]     = 温度[15:8]
     *    data[5]     = 温度[7:0]
     */
    raw_humi = ((uint32_t)data[1] << 12) | ((uint32_t)data[2] << 4) | ((uint32_t)(data[3] >> 4));
    raw_temp = (((uint32_t)(data[3] & 0x0F)) << 16) | ((uint32_t)data[4] << 8) | (uint32_t)data[5];

    /* 转换为物理值 */
    *humi = (float)raw_humi * 100.0f / 0x100000;           /* 湿度：%RH */
    *temp = (float)raw_temp * 200.0f / 0x100000 - 50.0f;   /* 温度：℃ */

    return DHT11_OK;
}
