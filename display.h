/* Shows the DHT11 readings on the board's colour LCD.
 * Uses Keil's GLCD driver that is already in the project
 * (GLCD.h + GLCD_16bitIF_STM32F4xx.c). All GLCD calls are in display.c,
 * so if the driver ever changes, only that file needs updating. */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>

typedef struct {
    int      valid;      /* 1 once at least one good reading exists */
    int      error;      /* 1 if the latest read failed             */
    int16_t  temp_x10;   /* last good temperature, 0.1 degC         */
    int16_t  hum_x10;    /* last good humidity, 0.1 %RH             */
    int16_t  tmin_x10;   /* lowest temperature since power-up       */
    int16_t  tmax_x10;   /* highest temperature since power-up      */
    uint32_t good;       /* number of good readings                 */
    uint32_t bad;        /* number of failed readings               */
} DisplayData;

void display_init(void);                    /* clears screen, draws the title */
void display_update(const DisplayData *d);  /* redraws the values             */
void display_model(const char *text);       /* line 1: forecast or status    */

#endif