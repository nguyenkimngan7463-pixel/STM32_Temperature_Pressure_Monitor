#include "ads1115.h"

extern I2C_HandleTypeDef hi2c1;

#define ADS1115_ADDR    (0x48 << 1)

#define REG_CONVERSION  0x00
#define REG_CONFIG      0x01

HAL_StatusTypeDef ADS1115_ReadRaw(int16_t *raw)
{
    uint8_t config[2] = {0xC5, 0x83};
    uint8_t buffer[2];

    // Cau hinh ADC
    HAL_StatusTypeDef status;

    status = HAL_I2C_Mem_Write(
        &hi2c1,
        ADS1115_ADDR,
        REG_CONFIG,
        I2C_MEMADD_SIZE_8BIT,
        config,
        2,
        100
    );

    if (status != HAL_OK) return status;

    // Cho ADC chuyen doi
    HAL_Delay(10);

    // Doc thanh ghi conversion
    status = HAL_I2C_Mem_Read(
        &hi2c1,
        ADS1115_ADDR,
        REG_CONVERSION,
        I2C_MEMADD_SIZE_8BIT,
        buffer,
        2,
        100
    );

    if (status != HAL_OK) return status;

    *raw = (int16_t)(
        ((uint16_t)buffer[0] << 8) | buffer[1]
    );

    return HAL_OK;
}

HAL_StatusTypeDef ADS1115_ReadTemperature(float *temp)
{
    int16_t raw;
    HAL_StatusTypeDef status;

    status = ADS1115_ReadRaw(&raw);

    if (status != HAL_OK) return status;

    // PGA +/- 2.048V
    float voltage = raw * 0.0000625f;

    // LM35: 10mV/°C
    *temp = voltage * 100.0f;

    return HAL_OK;
}
