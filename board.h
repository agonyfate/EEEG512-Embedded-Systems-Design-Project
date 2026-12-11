/* Board basics: clock, microsecond timer, status LEDs. */
#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

#define LED_HEART   6     /* PH6: toggles every sample */
#define LED_DHT     7     /* PH7: on = DHT11 fault     */
#define LED_BMP     3     /* PH3: on = BMP280 fault    */

void     clock_init(void);   /* 16 MHz HSI, all bus dividers = 1, FPU on */
void     tim2_init(void);    /* TIM2 counts microseconds                  */
uint32_t micros(void);
void     delay_us(uint32_t us);
void     delay_ms(uint32_t ms);
void     led_init(void);
void     led_set(uint32_t pin, int on);

#endif
