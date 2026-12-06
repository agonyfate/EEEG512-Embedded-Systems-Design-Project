#include "weather.h"

static HourSample win[WIN_HOURS];
static uint32_t   head, count;

static int32_t  acc_t, acc_h;
static uint32_t n;
static HourSample last;          /* repeated if an hour has no good reading */

void weather_add(int16_t temp_x10, int16_t hum_x10)
{
    acc_t += temp_x10;
    acc_h += hum_x10;
    n++;
}

HourSample weather_close_hour(void)
{
    if (n) {
        last.temp_x10 = (int16_t)(acc_t / (int32_t)n);
        last.hum_x10  = (int16_t)(acc_h / (int32_t)n);
    }
    win[head] = last;
    head = (head + 1u) % WIN_HOURS;
    if (count < WIN_HOURS) {
        count++;
    }
    acc_t = acc_h = 0;
    n = 0;
    return last;
}

uint32_t weather_hours(void)
{
    return count;
}

int weather_model_input(float in[WIN_HOURS][N_FEATURES])
{
    if (count < WIN_HOURS) {
        return 0;
    }
    for (uint32_t i = 0; i < WIN_HOURS; i++) {       /* full: oldest is at head */
        const HourSample *s = &win[(head + i) % WIN_HOURS];
        in[i][0] = (float)s->temp_x10 / 10.0f;      /* degC */
        in[i][1] = (float)s->hum_x10  / 10.0f;      /* %RH  */
    }
    return 1;
}