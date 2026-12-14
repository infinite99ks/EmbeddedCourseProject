/* io.c - GPIO, ADC, relays, temperature, alarm and door switch */

#include "app.h"

#ifndef GPIO_PORTB_ODR_R
#define GPIO_PORTB_ODR_R (*((volatile uint32_t *)0x4000550CU))
#endif

/* Pin helpers */
#define LAMP_PIN    GPIO_PORTA_DATA_BITS_R[0x04]
#define PLUG_PIN    GPIO_PORTA_DATA_BITS_R[0x08]
#define DOOR_READ() ((GPIO_PORTA_DATA_R & 0x10) ? 1U : 0U)

/* Shared state */
uint8_t lampOn     = 0;
uint8_t plugOn     = 0;
uint8_t alarmOn    = 0;
int32_t limitC     = DEFAULT_LIMIT_C;
int32_t lastTenths = 0;
uint8_t doorStable = 0;

/* Door debounce state */
static uint8_t doorCandidate = 0;
static uint8_t doorCount = 0;

/* ---------------- Relays ---------------- */

void lamp_set(uint8_t on)
{
    lampOn = on;
    uint8_t high = RELAY_ACTIVE_LOW ? !on : on;
    LAMP_PIN = high ? 0x04 : 0x00;
}

void plug_set(uint8_t on)
{
    plugOn = on;
    uint8_t high = RELAY_ACTIVE_LOW ? !on : on;
    PLUG_PIN = high ? 0x08 : 0x00;
}

/* ---------------- Init ---------------- */

void gpio_init(void)
{
    volatile int i;

    /* Clock ports A, B, E */
    SYSCTL_RCGCGPIO_R |= 0x13;
    while ((SYSCTL_PRGPIO_R & 0x13) != 0x13) { }

    /* Port A: relays out, door in with pull-up */
    lamp_set(0);
    plug_set(0);
    GPIO_PORTA_AFSEL_R &= ~0x1C;
    GPIO_PORTA_DIR_R   |=  0x0C;
    GPIO_PORTA_DIR_R   &= ~0x10;
    GPIO_PORTA_PUR_R   |=  0x10;
    GPIO_PORTA_DEN_R   |=  0x1C;

    /* Port B: UART1 and I2C0 alternate functions */
    GPIO_PORTB_AFSEL_R |= 0x0F;
    GPIO_PORTB_AMSEL_R &= ~0x0F;
    GPIO_PORTB_ODR_R   |= 0x08;
    GPIO_PORTB_PCTL_R   = (GPIO_PORTB_PCTL_R & 0xFFFF0000U)
                        | (GPIO_PCTL_PB0_U1RX | GPIO_PCTL_PB1_U1TX | 0x00003300U);
    GPIO_PORTB_DEN_R   |= 0x0F;

    /* Port E: PE3 analog input */
    GPIO_PORTE_AFSEL_R |=  0x08;
    GPIO_PORTE_DEN_R   &= ~0x08;
    GPIO_PORTE_DIR_R   &= ~0x08;
    GPIO_PORTE_AMSEL_R |=  0x08;

    /* Let pull-up settle */
    for (i = 0; i < 1000; i++) { }
}

void adc_init(void)
{
    SYSCTL_RCGCADC_R |= 0x01;
    while ((SYSCTL_PRADC_R & 0x01) == 0) { }

    ADC0_ACTSS_R &= ~ADC_ACTSS_ASEN3;                  /* Disable SS3 */
    ADC0_EMUX_R  &= ~ADC_EMUX_EM3_M;                   /* Software trigger */
    ADC0_SSMUX3_R = 0;                                 /* Channel AIN0 */
    ADC0_SSCTL3_R = ADC_SSCTL3_IE0 | ADC_SSCTL3_END0;  /* Single sample */
    ADC0_SAC_R    = 0x06;                              /* 64x oversampling */
    ADC0_IM_R    &= ~ADC_IM_MASK3;
    ADC0_CC_R     = ADC_CC_CS_PIOSC;                   /* PIOSC clock */
    ADC0_ACTSS_R |= ADC_ACTSS_ASEN3;                   /* Enable SS3 */
}

/* ---------------- Temperature ---------------- */

/* One ADC conversion */
uint32_t adc_read(void)
{
    uint32_t v;
    ADC0_ISC_R  = ADC_ISC_IN3;
    ADC0_PSSI_R = ADC_PSSI_SS3;
    while ((ADC0_RIS_R & ADC_RIS_INR3) == 0) { }
    v = ADC0_SSFIFO3_R & ADC_SSFIFO3_DATA_M;
    ADC0_ISC_R = ADC_ISC_IN3;
    return v;
}

/* Averaged reading in 0.1 C units (LM35: 10 mV per C) */
int32_t read_temp_tenths(void)
{
    uint32_t sum = 0;
    int i;
    for (i = 0; i < 16; i++) sum += adc_read();
    return (int32_t)((sum * 3300UL) / (4095UL * 16UL));
}

/* ---------------- Alarm ---------------- */

/* Raise or clear alarm against the limit */
void alarm_update(void)
{
    uint8_t a = (lastTenths > limitC * 10) ? 1 : 0;
    if (a != alarmOn) {
        alarmOn = a;
        send_alarm();
    }
}

/* ---------------- Door ---------------- */

void door_init(void)
{
    uint8_t raw = DOOR_READ();
    doorStable = doorCandidate = raw;
    doorCount = 0;
}

/* Debounce door switch, called every 1 ms */
void door_task(void)
{
    uint8_t raw = DOOR_READ();
    if (raw != doorCandidate) {
        doorCandidate = raw;
        doorCount = 0;
    } else if (doorCount < DEBOUNCE_MS) {
        doorCount++;
        if (doorCount == DEBOUNCE_MS && raw != doorStable) {
            doorStable = raw;
            send_door();
        }
    }
}
