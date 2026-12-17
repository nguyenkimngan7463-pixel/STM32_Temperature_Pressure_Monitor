#include "lcd_i2c.h"

extern I2C_HandleTypeDef hi2c1;

/* Common PCF8574 backpack mapping:
 * P0=RS, P1=RW, P2=EN, P3=Backlight, P4..P7=D4..D7.
 * Change address to (0x3F << 1) if your LCD uses 0x3F.
 */
#define LCD_ADDR       (0x27U << 1)
#define LCD_BACKLIGHT  0x08U
#define LCD_ENABLE     0x04U
#define LCD_RS         0x01U

static void LCD_ExpanderWrite(uint8_t data)
{
    uint8_t value = data | LCD_BACKLIGHT;
    HAL_I2C_Master_Transmit(&hi2c1, LCD_ADDR, &value, 1, 100);
}

static void LCD_PulseEnable(uint8_t data)
{
    LCD_ExpanderWrite(data | LCD_ENABLE);
    HAL_Delay(1);
    LCD_ExpanderWrite(data & (uint8_t)~LCD_ENABLE);
    HAL_Delay(1);
}

static void LCD_Write4Bits(uint8_t value)
{
    LCD_ExpanderWrite(value);
    LCD_PulseEnable(value);
}

static void LCD_Send(uint8_t value, uint8_t mode)
{
    uint8_t high = value & 0xF0U;
    uint8_t low  = (uint8_t)((value << 4) & 0xF0U);

    LCD_Write4Bits(high | mode);
    LCD_Write4Bits(low | mode);
}

static void LCD_Command(uint8_t command)
{
    LCD_Send(command, 0);
}

static void LCD_Data(uint8_t data)
{
    LCD_Send(data, LCD_RS);
}

void LCD_Init(void)
{
    HAL_Delay(50);
    LCD_Write4Bits(0x30);
    HAL_Delay(5);
    LCD_Write4Bits(0x30);
    HAL_Delay(1);
    LCD_Write4Bits(0x30);
    HAL_Delay(1);
    LCD_Write4Bits(0x20); /* 4-bit mode */

    LCD_Command(0x28);   /* 2 lines, 5x8 font */
    LCD_Command(0x0C);   /* Display ON, cursor OFF */
    LCD_Command(0x06);   /* Entry mode */
    LCD_Clear();
}

void LCD_Clear(void)
{
    LCD_Command(0x01);
    HAL_Delay(2);
}

void LCD_SetCursor(uint8_t row, uint8_t col)
{
    uint8_t address = (row == 0U) ? 0x00U : 0x40U;
    LCD_Command(0x80U | (address + col));
}

void LCD_Print(char *str)
{
    while (*str) {
        LCD_Data((uint8_t)*str++);
    }
}
