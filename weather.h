/* Turns the 5-second DHT11 readings into the model's input:
 * 12 hourly averages of (temperature degC, humidity %), oldest first.
 * model_scale() then normalises them with the training mean and std. */
#ifndef WEATHER_H
#define WEATHER_H

#include <stdint.h>

#define WIN_HOURS   12
#define N_FEATURES  2

/* Length of one "hour" in seconds. 3600 for real use.
 * Set to 60 for a demo: the window then fills in 12 minutes instead of 12 h. */
#define AGGREGATE_SECONDS  3600u

typedef struct {
    int16_t temp_x10;     /* 0.1 degC */
    int16_t hum_x10;      /* 0.1 %RH  */
} HourSample;

void       weather_add(int16_t temp_x10, int16_t hum_x10);  /* every good reading */
HourSample weather_close_hour(void);   /* pushes this hour's average, returns it */
uint32_t   weather_hours(void);        /* hours stored, 0..12                   */

/* Fills in[12][2] with real units (degC, %), oldest hour first.
 * Returns 1 if 12 hours are stored. */
int weather_model_input(float in[WIN_HOURS][N_FEATURES]);

#endif
