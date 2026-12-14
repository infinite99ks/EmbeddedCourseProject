/* comms.c - UART1 (HC-05), outgoing messages and command parser */

#include <string.h>
#include "app.h"

#define RX_MAX 32

/* Receive buffer state */
static char    rxBuf[RX_MAX];
static uint8_t rxLen = 0;
static uint8_t rxOverflow = 0;

/* ---------------- UART ---------------- */

/* 9600 baud, 8N1 */
void uart_init(void)
{
    SYSCTL_RCGCUART_R |= 0x02;
    while ((SYSCTL_PRUART_R & 0x02) == 0) { }

    UART1_CTL_R  &= ~UART_CTL_UARTEN;
    UART1_IBRD_R  = 104;
    UART1_FBRD_R  = 11;
    UART1_LCRH_R  = UART_LCRH_WLEN_8 | UART_LCRH_FEN;
    UART1_CC_R    = UART_CC_CS_PIOSC;
    UART1_CTL_R   = UART_CTL_UARTEN | UART_CTL_TXE | UART_CTL_RXE;
}

/* Send one character */
static void uart_putc(char c)
{
    while (UART1_FR_R & UART_FR_TXFF) { }
    UART1_DR_R = (uint32_t)(uint8_t)c;
}

/* Send a string */
static void uart_puts(const char *s)
{
    while (*s) uart_putc(*s++);
}

/* Send a signed integer */
static void uart_put_int(int32_t v)
{
    char b[12];
    int i = 0;
    if (v < 0) { uart_putc('-'); v = -v; }
    if (v == 0) b[i++] = '0';
    while (v > 0) { b[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) uart_putc(b[--i]);
}

/* Read one byte, -1 if none waiting */
static int uart_getc(void)
{
    if (UART1_FR_R & UART_FR_RXFE) return -1;
    return (int)(UART1_DR_R & UART_DR_DATA_M);
}

/* ---------------- Outgoing messages ---------------- */

void send_temp(void)
{
    uart_puts("TEMP:");
    uart_put_int(lastTenths / 10);
    uart_putc('.');
    uart_putc((char)('0' + (lastTenths % 10)));
    uart_putc('\n');
}

void send_door(void)
{
    uart_puts(doorStable == DOOR_CLOSED_LEVEL ? "DOOR:CLOSED\n" : "DOOR:OPEN\n");
}

void send_alarm(void)
{
    uart_puts(alarmOn ? "ALARM:1\n" : "ALARM:0\n");
}

/* Acknowledge a command */
static void send_ack(const char *cmd)
{
    uart_puts("ACK:");
    uart_puts(cmd);
    uart_putc('\n');
}

/* Reply to STATUS? with everything */
static void send_status(void)
{
    uart_puts(lampOn ? "LAMP:1\n" : "LAMP:0\n");
    uart_puts(plugOn ? "PLUG:1\n" : "PLUG:0\n");
    uart_puts("LIMIT:"); uart_put_int(limitC); uart_putc('\n');
    send_door();
    send_temp();
    send_alarm();
}

/* ---------------- Command parser ---------------- */

static void handle_command(const char *cmd)
{
    /* Relay and status commands */
    if      (strcmp(cmd, "LAMP:1") == 0) { lamp_set(1); send_ack(cmd); }
    else if (strcmp(cmd, "LAMP:0") == 0) { lamp_set(0); send_ack(cmd); }
    else if (strcmp(cmd, "PLUG:1") == 0) { plug_set(1); send_ack(cmd); }
    else if (strcmp(cmd, "PLUG:0") == 0) { plug_set(0); send_ack(cmd); }
    else if (strcmp(cmd, "STATUS?") == 0) { send_status(); }

    /* Temperature limit command */
    else if (strncmp(cmd, "LIMIT:", 6) == 0) {
        const char *p = cmd + 6;
        int neg = 0;
        int32_t v = 0;
        int digits = 0;
        if (*p == '-') { neg = 1; p++; }
        while (*p >= '0' && *p <= '9' && digits < 4) {
            v = v * 10 + (*p - '0');
            p++;
            digits++;
        }
        if (digits > 0 && *p == '\0') {
            if (neg) v = -v;
            if (v > 150) v = 150;
            if (v < -50) v = -50;
            limitC = v;
            send_ack(cmd);
            alarm_update();
        }
    }
    /* Unknown commands ignored */
}

/* Collect bytes into lines and dispatch them */
void rx_poll(void)
{
    int c;
    while ((c = uart_getc()) >= 0) {
        if (c == '\n') {
            if (!rxOverflow && rxLen > 0) {
                rxBuf[rxLen] = '\0';
                handle_command(rxBuf);
            }
            rxLen = 0;
            rxOverflow = 0;
        } else if (c == '\r') {
            /* Skip carriage return */
        } else if (rxLen < RX_MAX - 1) {
            if (c >= 'a' && c <= 'z') c -= 32;   /* Upper-case it */
            rxBuf[rxLen++] = (char)c;
        } else {
            rxOverflow = 1;                      /* Line too long */
        }
    }
}
