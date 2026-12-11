#include "stm32f4xx.h"
#include "board.h"

void clock_init(void)
{
#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    /* Allow full access to the FPU (CP10, CP11). Without this, the first
     * float instruction causes a HardFault. */
    SCB->CPACR |= (0xFUL << 20);
#endif
    RCC->CR |= RCC_CR_HSION;                         /* HSI on */
    while (!(RCC->CR & RCC_CR_HSIRDY)) {}

    /* System clock = HSI, AHB / APB1 / APB2 dividers = 1 -> all at 16 MHz */
    RCC->CFGR &= ~(RCC_CFGR_SW | RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {}
}

/* TIM2 is a 32-bit timer. Counting at 1 MHz, 1 count = 1 us. */
void tim2_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    TIM2->PSC = 15;                  /* 16 MHz / (15 + 1) = 1 MHz */
    TIM2->ARR = 0xFFFFFFFFu;
    TIM2->EGR = TIM_EGR_UG;          /* load the prescaler now */
    TIM2->CR1 = TIM_CR1_CEN;         /* start */
}

uint32_t micros(void)
{
    return TIM2->CNT;
}

/* Unsigned subtraction stays correct when the counter wraps (every 71 min) */
void delay_us(uint32_t us)
{
    uint32_t start = micros();
    while ((micros() - start) < us) {}
}

void delay_ms(uint32_t ms)
{
    while (ms--) {
        delay_us(1000);
    }
}

void led_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOHEN;
    GPIOH->MODER &= ~((3UL << (LED_HEART * 2)) | (3UL << (LED_DHT * 2)));
    GPIOH->MODER |=  ((1UL << (LED_HEART * 2)) | (1UL << (LED_DHT * 2)));
}

/* BSRR: bit n sets pin n, bit n+16 clears it. One write, no read-modify-write. */
void led_set(uint32_t pin, int on)
{
    GPIOH->BSRR = on ? (1UL << pin) : (1UL << (pin + 16));
}