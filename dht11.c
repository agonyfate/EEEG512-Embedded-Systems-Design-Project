/* Protocol (DHT11 datasheet):
 *   Start:    MCU pulls the line low >= 18 ms, then releases it
 *   Response: sensor pulls low ~80 us, then high ~80 us
 *   Each bit: low ~50 us, then high ~27 us for "0" or ~70 us for "1"
 *   40 bits:  humidity int, humidity dec, temp int, temp dec, checksum
 */
#include "stm32f4xx.h"
#include "dht11.h"
#include "board.h"

/* ---- The only two lines to change when moving the DHT11 ----------------
 * Example: PE2 -> GPIOE and 2.  PC8 -> GPIOC and 8. */
#define DHT_PORT   GPIOA
#define DHT_PIN    3    /* PA3 */
/* ------------------------------------------------------------------------ */

/* GPIO ports are 0x400 apart in memory (GPIOA, GPIOB, ... GPIOI), and their
 * clock-enable bits in RCC->AHB1ENR are bits 0, 1, ... 8 in the same order.
 * So the port's bit number is its distance from GPIOA divided by 0x400. */
#define DHT_PORT_INDEX  (((uint32_t)DHT_PORT - GPIOA_BASE) / 0x400UL)

#define DHT_LOW()      (DHT_PORT->BSRR = (1UL << (DHT_PIN + 16)))
#define DHT_RELEASE()  (DHT_PORT->BSRR = (1UL << DHT_PIN))
#define DHT_READ()     ((DHT_PORT->IDR >> DHT_PIN) & 1UL)

void dht_init(void)
{
    RCC->AHB1ENR |= (1UL << DHT_PORT_INDEX);   /* clock for the DHT11's port */
    DHT_RELEASE();                                   /* start high */
    /* Open drain output: the pin can pull low or let go, and IDR still
     * reads the real line level, so no switching between in and out. */
    DHT_PORT->OTYPER |= (1UL << DHT_PIN);
    DHT_PORT->PUPDR   = (DHT_PORT->PUPDR & ~(3UL << (DHT_PIN * 2))) | (1UL << (DHT_PIN * 2));
    DHT_PORT->MODER   = (DHT_PORT->MODER & ~(3UL << (DHT_PIN * 2))) | (1UL << (DHT_PIN * 2));
}

/* Wait for the line to reach `level`. Returns time taken in us, or -1. */
static int32_t wait_level(uint32_t level, uint32_t timeout_us)
{
    uint32_t start = micros();
    while (DHT_READ() != level) {
        if ((micros() - start) > timeout_us) {
            return -1;
        }
    }
    return (int32_t)(micros() - start);
}

int dht_read(int16_t *temp_x10, int16_t *hum_x10)
{
    uint8_t d[5] = {0};

    DHT_LOW();
    delay_ms(20);
    DHT_RELEASE();

    if (wait_level(0, 200) < 0 || wait_level(1, 200) < 0 || wait_level(0, 200) < 0) {
        return DHT_ERR_NO_REPLY;
    }

    for (int i = 0; i < 40; i++) {
        if (wait_level(1, 150) < 0) {                /* end of the 50 us low */
            return DHT_ERR_TIMEOUT;
        }
        int32_t high_us = wait_level(0, 150);        /* length of the high */
        if (high_us < 0) {
            return DHT_ERR_TIMEOUT;
        }
        d[i / 8] <<= 1;
        if (high_us > 45) {                          /* longer than ~45 us = "1" */
            d[i / 8] |= 1u;
        }
    }

    if ((uint8_t)(d[0] + d[1] + d[2] + d[3]) != d[4]) {
        return DHT_ERR_CHECKSUM;
    }

    *hum_x10  = (int16_t)(d[0] * 10 + d[1]);
    *temp_x10 = (int16_t)(d[2] * 10 + (d[3] & 0x7F));
    if (d[3] & 0x80) {                               /* negative temperature */
        *temp_x10 = (int16_t)(-*temp_x10);
    }
    return DHT_OK;
}