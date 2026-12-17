#include "main.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

/* =====================================================
                  BIEN TOAN CUC
   ===================================================== */

I2C_HandleTypeDef hi2c1;

float pressure_zero_voltage = 0.0f;

/* =====================================================
             CAU HINH ADS1115 VA LCD 2004A
   ===================================================== */

#define ADS1115_ADDR              (0x48 << 1)
#define LCD_ADDR                  (0x27 << 1)

#define ADS1115_REG_CONV          0x00
#define ADS1115_REG_CONFIG        0x01

/* ADS1115 AIN0 so voi GND - LM35 */
#define ADS1115_CONFIG_LM35_H     0xC5
#define ADS1115_CONFIG_LM35_L     0x83

/* ADS1115 AIN2 so voi GND - Cam bien ap suat */
#define ADS1115_CONFIG_PRESS_H    0xE5
#define ADS1115_CONFIG_PRESS_L    0x83

#define ADS1115_PGA_VOLTAGE       2.048f

#define LM35_NUM_SAMPLES          5
#define PRESSURE_NUM_SAMPLES      20
#define ZERO_CALIBRATION_SAMPLES  50

/* He so hieu chuan ap suat: kPa/V.
   Can hieu chuan theo cam bien thuc te. */
#define PRESSURE_SENSITIVITY      100.0f

/* Chieu thay doi dien ap:
   +1.0: dien ap tang khi bom khi
   -1.0: dien ap giam khi bom khi
   Ban dau de +1.0 de kiem tra dau; neu ap suat hien am khi bom,
   doi thanh -1.0. He so 100.0 chi la tam thoi, can hieu chuan sau.
*/
#define PRESSURE_DIRECTION        1.0f

#define PRESSURE_DEADBAND_KPA     0.08f
#define PRESSURE_MAX_KPA          40.0f

#define LCD_COLS                  20

/* =====================================================
                    KHAI BAO HAM
   ===================================================== */

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
void Error_Handler(void);

/* ADS1115 */
static HAL_StatusTypeDef ADS1115_ReadRaw(uint8_t config_h,
                                         uint8_t config_l,
                                         int16_t *raw);

static HAL_StatusTypeDef ADS1115_ReadAverage(uint8_t config_h,
                                             uint8_t config_l,
                                             uint8_t samples,
                                             int16_t *raw);

static float ADS1115_ReadVoltage(int16_t raw);

/* LM35 */
static HAL_StatusTypeDef LM35_ReadTemperature(float *temperature,
                                               float *voltage_out);

/* Ap suat */
static float ADS1115_CalibratePressureZero(void);
static float VoltageToPressure(float voltage);

/* LCD 2004A I2C */
static HAL_StatusTypeDef LCD_WriteByte(uint8_t data);
static void LCD_SendNibble(uint8_t nibble, uint8_t rs);
static void LCD_SendCommand(uint8_t cmd);
static void LCD_SendData(uint8_t data);
static void LCD_SendString(const char *str);
static void LCD_SetCursor(uint8_t row, uint8_t col);
static void LCD_Clear(void);
static void LCD_Init(void);
static void LCD_PrintLine(uint8_t row, const char *str);

/* =====================================================
                         HAM MAIN
   ===================================================== */

int main(void)
{
    HAL_Init();

    SystemClock_Config();

    MX_GPIO_Init();

    MX_I2C1_Init();

    HAL_Delay(200);

    /* Khoi tao LCD 2004A */
    LCD_Init();
    LCD_Clear();

    LCD_SetCursor(0, 0);
    LCD_SendString("HE THONG DO LUONG");

    LCD_SetCursor(1, 0);
    LCD_SendString("NHIET DO - AP SUAT");

    LCD_SetCursor(2, 0);
    LCD_SendString("DANG KHOI DONG...");

    HAL_Delay(1500);

    LCD_Clear();

    /* Kiem tra ADS1115 */
    if (HAL_I2C_IsDeviceReady(&hi2c1,
                              ADS1115_ADDR,
                              3,
                              100) != HAL_OK)
    {
        LCD_PrintLine(0, "LOI ADS1115");
        LCD_PrintLine(1, "KIEM TRA DAY NOI");
        LCD_PrintLine(2, "SDA / SCL / VCC");

        while (1)
        {
            HAL_Delay(500);
        }
    }

    float temperature = 0.0f;
    float lm35_voltage = 0.0f;
    float pressure_voltage = 0.0f;
    float pressure_kPa = 0.0f;
    float pressure_filtered = 0.0f;

    int16_t pressure_raw = 0;

    char buffer[21];

    /* =================================================
              TU DONG HIEU CHUAN DIEM 0 AP SUAT
       ================================================= */

    LCD_Clear();
    LCD_PrintLine(0, "HIEU CHUAN AP SUAT");
    LCD_PrintLine(1, "KHONG CO AP SUAT");
    LCD_PrintLine(2, "DANG LAY MAU");

    HAL_Delay(1000);

    pressure_zero_voltage = ADS1115_CalibratePressureZero();

    if (pressure_zero_voltage <= -90.0f)
    {
        LCD_Clear();
        LCD_PrintLine(0, "LOI HIEU CHUAN");
        LCD_PrintLine(1, "KIEM TRA ADS1115");
        LCD_PrintLine(2, "KET NOI CAM BIEN");

        while (1)
        {
            HAL_Delay(500);
        }
    }

    LCD_Clear();

    LCD_PrintLine(0, "HIEU CHUAN THANH CONG");

    snprintf(buffer, sizeof(buffer),
             "V0: %.4f V", pressure_zero_voltage);
    LCD_PrintLine(1, buffer);

    HAL_Delay(1500);

    LCD_Clear();

    /* =================================================
                      VONG LAP CHINH
       ================================================= */

    while (1)
    {
        /* ---------------------------------------------
                    DOC NHIET DO LM35 - AIN0
           --------------------------------------------- */

        if (LM35_ReadTemperature(&temperature, &lm35_voltage) == HAL_OK)
        {
            /* Dong 1: Nhiet do LM35 */
            snprintf(buffer, sizeof(buffer),
                     "NHIET DO: %5.1f C", temperature);
            LCD_PrintLine(0, buffer);
        }
        else
        {
            LCD_PrintLine(0, "LM35: LOI DOC ADC");
        }

        /* ---------------------------------------------
                   DOC AP SUAT - AIN2
           --------------------------------------------- */

        if (ADS1115_ReadAverage(ADS1115_CONFIG_PRESS_H,
                                ADS1115_CONFIG_PRESS_L,
                                PRESSURE_NUM_SAMPLES,
                                &pressure_raw) == HAL_OK)
        {
            pressure_voltage = ADS1115_ReadVoltage(pressure_raw);

            pressure_kPa = VoltageToPressure(pressure_voltage);

            /* Loc EMA.
               Lan dau tien gan truc tiep gia tri do. */
            static uint8_t pressure_filter_initialized = 0;

            if (pressure_filter_initialized == 0)
            {
                pressure_filtered = pressure_kPa;
                pressure_filter_initialized = 1;
            }
            else
            {
                pressure_filtered =
                    (0.7f * pressure_filtered) +
                    (0.3f * pressure_kPa);
            }

            if (fabsf(pressure_filtered) < PRESSURE_DEADBAND_KPA)
            {
                pressure_filtered = 0.0f;
            }

            /* Dong 2: Ap suat */
            snprintf(buffer, sizeof(buffer),
                     "AP SUAT:  %6.2f kPa", pressure_filtered);
            LCD_PrintLine(1, buffer);

            /* Dong 3: Dien ap dau ra cua LM35 */
            snprintf(buffer, sizeof(buffer),
                     "LM35:  %5.3f V", lm35_voltage);
            LCD_PrintLine(2, buffer);

            /* Dong 4: Dien ap cam bien ap suat.
               Khong hien thi ADC raw tren LCD. */
            snprintf(buffer, sizeof(buffer),
                     "P CAM BIEN: %5.3f V", pressure_voltage);
            LCD_PrintLine(3, buffer);
        }
        else
        {
            LCD_PrintLine(1, "AP SUAT: LOI DOC ADC");
            LCD_PrintLine(2, "KIEM TRA CAM BIEN");
            LCD_PrintLine(3, "KIEM TRA DUONG I2C");
        }

        HAL_Delay(300);
    }
}

/* =====================================================
             DOC MOT LAN ADC ADS1115
   ===================================================== */

static HAL_StatusTypeDef ADS1115_ReadRaw(uint8_t config_h,
                                         uint8_t config_l,
                                         int16_t *raw)
{
    uint8_t config[3];
    uint8_t data[2];
    uint8_t reg;

    if (raw == NULL)
    {
        return HAL_ERROR;
    }

    /* Gui cau hinh kenh ADC */
    config[0] = ADS1115_REG_CONFIG;
    config[1] = config_h;
    config[2] = config_l;

    if (HAL_I2C_Master_Transmit(&hi2c1,
                                ADS1115_ADDR,
                                config,
                                3,
                                100) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Cho ADS1115 chuyen doi xong */
    HAL_Delay(10);

    /* Chon thanh ghi Conversion */
    reg = ADS1115_REG_CONV;

    if (HAL_I2C_Master_Transmit(&hi2c1,
                                ADS1115_ADDR,
                                &reg,
                                1,
                                100) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Doc 2 byte ADC */
    if (HAL_I2C_Master_Receive(&hi2c1,
                              ADS1115_ADDR,
                              data,
                              2,
                              100) != HAL_OK)
    {
        return HAL_ERROR;
    }

    *raw = (int16_t)(((uint16_t)data[0] << 8) | data[1]);

    return HAL_OK;
}

/* =====================================================
            DOC ADC TRUNG BINH, LOAI NHIEM
   ===================================================== */

static HAL_StatusTypeDef ADS1115_ReadAverage(uint8_t config_h,
                                             uint8_t config_l,
                                             uint8_t samples,
                                             int16_t *raw)
{
    int32_t sum = 0;
    int16_t temp;
    int16_t min_val = 32767;
    int16_t max_val = -32768;

    if ((raw == NULL) || (samples < 3))
    {
        return HAL_ERROR;
    }

    for (uint8_t i = 0; i < samples; i++)
    {
        if (ADS1115_ReadRaw(config_h, config_l, &temp) != HAL_OK)
        {
            return HAL_ERROR;
        }

        if (temp < min_val)
        {
            min_val = temp;
        }

        if (temp > max_val)
        {
            max_val = temp;
        }

        sum += temp;
    }

    /* Lo bo mau lon nhat va nho nhat */
    sum = sum - min_val - max_val;

    *raw = (int16_t)(sum / (samples - 2));

    return HAL_OK;
}

/* =====================================================
                CHUYEN ADC RAW SANG DIEN AP
   ===================================================== */

static float ADS1115_ReadVoltage(int16_t raw)
{
    return ((float)raw * ADS1115_PGA_VOLTAGE) / 32768.0f;
}

/* =====================================================
                    DOC NHIET DO LM35
   ===================================================== */

static HAL_StatusTypeDef LM35_ReadTemperature(float *temperature,
                                               float *voltage_out)
{
    int16_t raw;
    float voltage;

    if ((temperature == NULL) || (voltage_out == NULL))
    {
        return HAL_ERROR;
    }

    if (ADS1115_ReadAverage(ADS1115_CONFIG_LM35_H,
                            ADS1115_CONFIG_LM35_L,
                            LM35_NUM_SAMPLES,
                            &raw) != HAL_OK)
    {
        return HAL_ERROR;
    }

    voltage = ADS1115_ReadVoltage(raw);

    /* Tra dien ap LM35 de hien thi tren LCD.
       LM35: 10mV tuong ung 1 do C, T = V x 100. */
    *voltage_out = voltage;
    *temperature = voltage * 100.0f;

    return HAL_OK;
}

/* =====================================================
              TU DONG HIEU CHUAN DIEM 0 AP SUAT
   ===================================================== */

static float ADS1115_CalibratePressureZero(void)
{
    int16_t raw;
    float sum_voltage = 0.0f;

    /* Doc bo 5 mau dau de on dinh */
    for (int i = 0; i < 5; i++)
    {
        if (ADS1115_ReadRaw(ADS1115_CONFIG_PRESS_H,
                            ADS1115_CONFIG_PRESS_L,
                            &raw) != HAL_OK)
        {
            return -99.0f;
        }
    }

    /* Lay 50 mau tai diem 0 */
    for (int i = 0; i < ZERO_CALIBRATION_SAMPLES; i++)
    {
        if (ADS1115_ReadRaw(ADS1115_CONFIG_PRESS_H,
                            ADS1115_CONFIG_PRESS_L,
                            &raw) != HAL_OK)
        {
            return -99.0f;
        }

        sum_voltage += ADS1115_ReadVoltage(raw);
    }

    return sum_voltage / ZERO_CALIBRATION_SAMPLES;
}

/* =====================================================
             CHUYEN DIEN AP SANG AP SUAT kPa
   ===================================================== */

static float VoltageToPressure(float voltage)
{
    float delta_voltage;
    float pressure;

    /* Chenh lech dien ap so voi diem 0 luc khoi dong */
    delta_voltage = voltage - pressure_zero_voltage;

    /* Nhan he so chieu va do nhay */
    pressure = PRESSURE_DIRECTION *
               delta_voltage *
               PRESSURE_SENSITIVITY;

    /* Vung chet doi xung quanh 0 kPa */
    if (fabsf(pressure) < PRESSURE_DEADBAND_KPA)
    {
        pressure = 0.0f;
    }

    /* Gioi han ca hai chieu de phuc vu kiem tra dau tin hieu */
    if (pressure > PRESSURE_MAX_KPA)
    {
        pressure = PRESSURE_MAX_KPA;
    }

    if (pressure < -PRESSURE_MAX_KPA)
    {
        pressure = -PRESSURE_MAX_KPA;
    }

    /* Khong ep ap suat am ve 0 trong giai doan kiem tra.
       Neu bom khi ma LCD hien so am, doi PRESSURE_DIRECTION = -1.0f. */
    return pressure;
}

/* =====================================================
                    LCD 2004A I2C
   ===================================================== */

/* Mapping PCF8574:
   P0 = RS
   P1 = RW
   P2 = EN
   P3 = Backlight
   P4-P7 = D4-D7
*/

static HAL_StatusTypeDef LCD_WriteByte(uint8_t data)
{
    return HAL_I2C_Master_Transmit(&hi2c1,
                                   LCD_ADDR,
                                   &data,
                                   1,
                                   100);
}

static void LCD_SendNibble(uint8_t nibble, uint8_t rs)
{
    uint8_t data = nibble & 0xF0;

    if (rs)
    {
        data |= 0x01;
    }

    /* Bat den nen */
    data |= 0x08;

    /* EN = 1 */
    LCD_WriteByte(data | 0x04);
    HAL_Delay(1);

    /* EN = 0 */
    LCD_WriteByte(data);
    HAL_Delay(1);
}

static void LCD_SendCommand(uint8_t cmd)
{
    LCD_SendNibble(cmd & 0xF0, 0);
    LCD_SendNibble((cmd << 4) & 0xF0, 0);

    if ((cmd == 0x01) || (cmd == 0x02))
    {
        HAL_Delay(2);
    }
}

static void LCD_SendData(uint8_t data)
{
    LCD_SendNibble(data & 0xF0, 1);
    LCD_SendNibble((data << 4) & 0xF0, 1);
}

static void LCD_Clear(void)
{
    LCD_SendCommand(0x01);
    HAL_Delay(2);
}

/* Dia chi DDRAM cua LCD 2004A:
   Dong 1: 0x00
   Dong 2: 0x40
   Dong 3: 0x14
   Dong 4: 0x54
*/
static void LCD_SetCursor(uint8_t row, uint8_t col)
{
    static const uint8_t row_offsets[] =
    {
        0x00,
        0x40,
        0x14,
        0x54
    };

    if (row > 3)
    {
        row = 3;
    }

    if (col > 19)
    {
        col = 19;
    }

    LCD_SendCommand(0x80 | (row_offsets[row] + col));
}

static void LCD_SendString(const char *str)
{
    while (*str)
    {
        LCD_SendData((uint8_t)*str);
        str++;
    }
}

/* In mot dong va xoa cac ky tu con du */
static void LCD_PrintLine(uint8_t row, const char *str)
{
    uint8_t i = 0;

    LCD_SetCursor(row, 0);

    while ((*str != '\0') && (i < LCD_COLS))
    {
        LCD_SendData((uint8_t)*str);
        str++;
        i++;
    }

    while (i < LCD_COLS)
    {
        LCD_SendData(' ');
        i++;
    }
}

static void LCD_Init(void)
{
    HAL_Delay(50);

    LCD_SendNibble(0x30, 0);
    HAL_Delay(5);

    LCD_SendNibble(0x30, 0);
    HAL_Delay(1);

    LCD_SendNibble(0x30, 0);
    HAL_Delay(1);

    LCD_SendNibble(0x20, 0);
    HAL_Delay(1);

    /* Che do 4 bit, 2-line instruction mode.
       LCD 2004A van dung lenh function set 0x28;
       dia chi 4 dong duoc xu ly trong LCD_SetCursor(). */
    LCD_SendCommand(0x28);

    /* Bat hien thi, tat con tro */
    LCD_SendCommand(0x0C);

    /* Tu dong tang con tro */
    LCD_SendCommand(0x06);

    LCD_Clear();

    HAL_Delay(5);
}

/* =====================================================
                    SYSTEM CLOCK 72MHz
   ===================================================== */

void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;

    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        Error_Handler();
    }

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK |
                                  RCC_CLOCKTYPE_SYSCLK |
                                  RCC_CLOCKTYPE_PCLK1 |
                                  RCC_CLOCKTYPE_PCLK2;

    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct,
                            FLASH_LATENCY_2) != HAL_OK)
    {
        Error_Handler();
    }
}

/* =====================================================
                         I2C1 INIT
   ===================================================== */

static void MX_I2C1_Init(void)
{
    __HAL_RCC_I2C1_CLK_ENABLE();

    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = 100000;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(&hi2c1) != HAL_OK)
    {
        Error_Handler();
    }
}

/* =====================================================
                         GPIO INIT
   ===================================================== */

static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_AFIO_CLK_ENABLE();

    /* PB6 = I2C1_SCL
       PB7 = I2C1_SDA */
    GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Pull = GPIO_NOPULL;

    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
}

/* =====================================================
                      ERROR HANDLER
   ===================================================== */

void Error_Handler(void)
{
    __disable_irq();

    while (1)
    {
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
}
#endif
