/* main.c - clock setup, SysTick timing and main loop */

#include "app.h"

/* Force 16 MHz PIOSC clock */
static void clock_init(void)
{
    volatile int i;

    SYSCTL_RCC_R  &= ~SYSCTL_RCC_IOSCDIS;
    SYSCTL_RCC2_R |= SYSCTL_RCC2_BYPASS2;
    SYSCTL_RCC_R  |= SYSCTL_RCC_BYPASS;
    SYSCTL_RCC_R   = (SYSCTL_RCC_R & ~SYSCTL_RCC_OSCSRC_M) | SYSCTL_RCC_OSCSRC_INT;
    SYSCTL_RCC_R  &= ~SYSCTL_RCC_USESYSDIV;
    SYSCTL_RCC2_R &= ~SYSCTL_RCC2_USERCC2;

    for (i = 0; i < 1000; i++) { }
}

/* 1 ms polled SysTick */
static void systick_init(void)
{
    NVIC_ST_CTRL_R    = 0;
    NVIC_ST_RELOAD_R  = 16000 - 1;
    NVIC_ST_CURRENT_R = 0;
    NVIC_ST_CTRL_R    = NVIC_ST_CTRL_CLK_SRC | NVIC_ST_CTRL_ENABLE;
}

int main(void)
{
    uint16_t ms = 0;
    uint32_t adcSum = 0;
    uint16_t adcSamples = 0;

    /* Initialise peripherals */
    clock_init();
    gpio_init();
    uart_init();
    adc_init();
    systick_init();
    door_init();

    /* First reading and LCD splash */
    lastTenths = read_temp_tenths();
    lcd_init();
    lcd_update_temp();

    while (1) {
        rx_poll();

        /* Runs once per millisecond */
        if (NVIC_ST_CTRL_R & NVIC_ST_CTRL_COUNT) {
            door_task();

            /* Sample ADC every 50 ms */
            if ((ms % 50) == 0) {
                adcSum += adc_read();
                adcSamples++;
            }

            /* Runs once per second */
            if (++ms >= 1000) {
                ms = 0;
                if (adcSamples > 0) {
                    lastTenths = (int32_t)((adcSum * 3300UL) / (4095UL * adcSamples));
                    adcSum = 0;
                    adcSamples = 0;
                }
                send_temp();
                alarm_update();
                lcd_update_temp();
            }
        }
    }
}
