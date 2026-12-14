/* lcd.c - I2C0 driver and 16x2 LCD (PCF8574 backpack) */

#include "app.h"

/* I2C0 master registers, in case tm4c.h omits them */
#ifndef I2C0_MSA_R
#define I2C0_MSA_R   (*((volatile uint32_t *)0x40020000U))
#endif
#ifndef I2C0_MCS_R
#define I2C0_MCS_R   (*((volatile uint32_t *)0x40020004U))
#endif
#ifndef I2C0_MDR_R
#define I2C0_MDR_R   (*((volatile uint32_t *)0x40020008U))
#endif
#ifndef I2C0_MTPR_R
#define I2C0_MTPR_R  (*((volatile uint32_t *)0x4002000CU))
#endif
#ifndef I2C0_MCR_R
#define I2C0_MCR_R   (*((volatile uint32_t *)0x40020020U))
#endif

/* Detected LCD address */
static uint8_t lcdAddr = 0x27U;

/* ---------------- Delays ---------------- */

/* Busy-wait microseconds at 16 MHz */
static void lcd_delay_us(uint32_t us)
{
    volatile uint32_t count = us * 4U;
    while (count--) { }
}

/* Busy-wait milliseconds */
static void lcd_delay_ms(uint32_t ms)
{
    while (ms--) lcd_delay_us(1000U);
}

/* ---------------- I2C ---------------- */

/* Enable I2C0 at 100 kHz */
static void i2c0_init(void)
{
    SYSCTL_RCGCI2C_R |= 0x01U;
    while ((SYSCTL_PRI2C_R & 0x01U) == 0U) { }

    I2C0_MCR_R  = 0x10U;
    I2C0_MTPR_R = 7U;
}

/* Write one byte, returns non-zero on error */
static uint8_t i2c0_write_byte(uint8_t addr7, uint8_t data)
{
    uint32_t timeout = 10000U;
    I2C0_MSA_R = ((uint32_t)addr7 << 1) | 0x00U;
    I2C0_MDR_R = data;
    I2C0_MCS_R = 0x07U;
    while ((I2C0_MCS_R & 0x01U) != 0U) {
        if (--timeout == 0U) return 1U;
    }
    return (uint8_t)(I2C0_MCS_R & 0x02U);
}

/* ---------------- LCD low level ---------------- */

/* PCF8574: P0=RS, P1=RW, P2=E, P3=backlight, P4..P7=D4..D7 */
static void lcd_write_nibble(uint8_t nibble, uint8_t rs)
{
    uint8_t base = (uint8_t)(((nibble & 0x0FU) << 4) | 0x08U | (rs ? 0x01U : 0x00U));
    (void)i2c0_write_byte(lcdAddr, (uint8_t)(base | 0x04U));   /* E high */
    lcd_delay_us(2);
    (void)i2c0_write_byte(lcdAddr, base);                      /* E low */
    lcd_delay_us(50);
}

/* Send a command byte */
static void lcd_cmd(uint8_t cmd)
{
    lcd_write_nibble((uint8_t)(cmd >> 4), 0U);
    lcd_write_nibble((uint8_t)(cmd & 0x0FU), 0U);
    if (cmd == 0x01U || cmd == 0x02U) lcd_delay_ms(2);
}

/* Send one character */
static void lcd_putc(char c)
{
    lcd_write_nibble((uint8_t)(((uint8_t)c) >> 4), 1U);
    lcd_write_nibble((uint8_t)(((uint8_t)c) & 0x0FU), 1U);
}

/* Send a string */
static void lcd_puts(const char *s)
{
    while (*s) lcd_putc(*s++);
}

/* ---------------- LCD public ---------------- */

void lcd_init(void)
{
    i2c0_init();
    lcd_delay_ms(20);

    /* Find backpack address */
    if (i2c0_write_byte(0x27U, 0x08U) == 0U) {
        lcdAddr = 0x27U;
    } else if (i2c0_write_byte(0x3FU, 0x08U) == 0U) {
        lcdAddr = 0x3FU;
    }

    /* Switch controller to 4-bit mode */
    lcd_write_nibble(0x03U, 0U);
    lcd_delay_ms(5);
    lcd_write_nibble(0x03U, 0U);
    lcd_delay_ms(1);
    lcd_write_nibble(0x03U, 0U);
    lcd_delay_ms(1);
    lcd_write_nibble(0x02U, 0U);
    lcd_delay_ms(1);

    /* Display configuration */
    lcd_cmd(0x28U);     /* 4-bit, 2 lines */
    lcd_cmd(0x0CU);     /* Display on, cursor off */
    lcd_cmd(0x06U);     /* Auto-increment */
    lcd_cmd(0x01U);     /* Clear */

    /* Static title */
    lcd_cmd(0x80U);
    lcd_puts("Temperature:");
}

/* Show current temperature on row 2 */
void lcd_update_temp(void)
{
    int32_t t = lastTenths;
    int32_t whole;
    int32_t frac;
    char buf[12];
    int i = 0;
    int printed = 0;

    lcd_cmd(0xC0U);

    /* Sign */
    if (t < 0) {
        lcd_putc('-');
        printed++;
        t = -t;
    }

    whole = t / 10;
    frac  = t % 10;

    /* Whole digits */
    if (whole == 0) buf[i++] = '0';
    while (whole > 0) {
        buf[i++] = (char)('0' + (whole % 10));
        whole /= 10;
    }
    while (i > 0) {
        lcd_putc(buf[--i]);
        printed++;
    }

    /* Fraction and unit */
    lcd_putc('.');
    lcd_putc((char)('0' + frac));
    lcd_putc((char)0xDF);
    lcd_putc('C');
    printed += 4;

    /* Blank leftover characters */
    while (printed < 16) {
        lcd_putc(' ');
        printed++;
    }
}
