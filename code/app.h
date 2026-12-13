#ifndef APP_H
#define APP_H

#include <stdint.h>
#include "tm4c.h"

/* User settings */
#define RELAY_ACTIVE_LOW   1
#define DOOR_CLOSED_LEVEL  0
#define DEBOUNCE_MS        20
#define DEFAULT_LIMIT_C    30

/* Shared state (defined in io.c) */
extern uint8_t lampOn;
extern uint8_t plugOn;
extern uint8_t alarmOn;
extern int32_t limitC;
extern int32_t lastTenths;
extern uint8_t doorStable;

/* io.c: GPIO, ADC, relays, temperature, alarm, door */
void     gpio_init(void);
void     adc_init(void);
void     lamp_set(uint8_t on);
void     plug_set(uint8_t on);
uint32_t adc_read(void);
int32_t  read_temp_tenths(void);
void     alarm_update(void);
void     door_init(void);
void     door_task(void);

/* comms.c: UART, outgoing messages, command parser */
void uart_init(void);
void send_temp(void);
void send_door(void);
void send_alarm(void);
void rx_poll(void);

/* lcd.c: I2C LCD */
void lcd_init(void);
void lcd_update_temp(void);

#endif
