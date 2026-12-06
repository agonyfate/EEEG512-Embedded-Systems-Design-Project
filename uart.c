#include "stm32f4xx.h"
#include "uart.h"

void uart_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    /* PA2: alternate function mode (MODER = 10), AF7 = USART2 */
    GPIOA->MODER  &= ~(3UL << (2 * 2));
    GPIOA->MODER  |=  (2UL << (2 * 2));
    GPIOA->AFR[0] &= ~(0xFUL << (2 * 4));
    GPIOA->AFR[0] |=  (7UL << (2 * 4));

    USART2->BRR = 139;                         /* 16 000 000 / 115 200 = 138.9 */
    USART2->CR1 = USART_CR1_UE | USART_CR1_TE; /* enable USART, enable TX */
}

void uart_putc(char c)
{
    while (!(USART2->SR & USART_SR_TXE)) {}    /* wait until TX register empty */
    USART2->DR = (uint8_t)c;

    /* Same character to the debugger over SWO (ITM port 0), so the output
     * also shows in Keil's Debug (printf) Viewer without a USB-TTL adapter.
     * ITM_SendChar does nothing when no debugger has trace turned on. */
    ITM_SendChar((uint32_t)(uint8_t)c);
}

void uart_print(const char *s)
{
    while (*s) {
        uart_putc(*s++);
    }
}

/* Integer to text without printf (keeps the build small and library-free) */
void uart_print_int(int32_t v)
{
    char buf[11];
    int i = 0;
    uint32_t u;

    if (v < 0) {
        uart_putc('-');
        u = (uint32_t)(-(v + 1)) + 1u;
    } else {
        u = (uint32_t)v;
    }
    do {
        buf[i++] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u);
    while (i) {
        uart_putc(buf[--i]);
    }
}

void uart_print_hex8(uint8_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    uart_print("0x");
    uart_putc(hex[v >> 4]);
    uart_putc(hex[v & 0xF]);
}