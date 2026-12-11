/* Weather station: DHT11 temperature and humidity on STM32F407 (MCBSTM32F400).
 *
 * Register-level, no HAL. Modules:
 *   board    clock (16 MHz HSI), microsecond timer TIM2, LEDs PH6 / PH7
 *   uart     text output: USART2 TX on PA2 and the ULINK printf viewer (SWO)
 *   dht11    DHT11 driver, data pin PA3 (set in dht11.c)
 *   display  readings on the board's LCD (Keil GLCD driver)
 *   model    model_weights.h: small dense network, runs from one reading
 *
 * Every 5 s: read the DHT11, predict temperature and humidity 1 hour ahead
 * from the current reading and the time of day, update the LCD and LEDs,
 * print one CSV line. Predictions start with the first good reading.
 *
 * Time of day: software clock, starts at the build time (PC local time)
 * when the board boots. Rebuild and flash right before a run, and keep
 * the board powered. A power cycle resets the clock to the build time.
 *
 * CSV columns:  ms, temp_x10, hum_x10, dht_err, pred_temp_x10, pred_hum_x10
 *   253 = 25.3 degC, 670 = 67.0 %RH, dht_err 0 = OK (codes in dht11.h)
 *   pred_* = forecast for 1 hour after this line.
 */
#include <stdint.h>
#include "board.h"
#include "uart.h"
#include "dht11.h"
#include "display.h"
#include "model_weights.h"      /* include in this file only */

#if FC_NUM_INPUTS != 6 || FC_NUM_OUTPUTS != 2
#error "model_weights.h is not the 6-input, 2-output forecast model"
#endif

#define SAMPLE_PERIOD_MS   5000u

/* ------------------------------------------------------------------
 * Software time of day, set from the build time.
 * To set a fixed start instead, assign tod_start_s (seconds since local
 * midnight) and tod_start_doy (1..366) at the end of tod_init().
 * ------------------------------------------------------------------ */
static uint32_t tod_start_s;
static uint32_t tod_elapsed_s;
static int      tod_start_doy;

static int digit2(const char *s)
{
    return (s[0] - '0') * 10 + (s[1] - '0');
}

static void tod_init(void)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static const int cum[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    const char *date = __DATE__;            /* "Dec 11 2026" */
    const char *time = __TIME__;            /* "13:45:09"    */
    int m = 0, i, day, year;

    for (i = 0; i < 12; i++) {
        if (date[0] == months[3 * i] && date[1] == months[3 * i + 1] &&
            date[2] == months[3 * i + 2]) {
            m = i;
            break;
        }
    }
    day  = ((date[4] == ' ') ? 0 : (date[4] - '0')) * 10 + (date[5] - '0');
    year = (date[7] - '0') * 1000 + (date[8] - '0') * 100 +
           (date[9] - '0') * 10 + (date[10] - '0');

    tod_start_doy = cum[m] + day;
    if (m > 1 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) {
        tod_start_doy++;
    }
    tod_start_s = (uint32_t)digit2(&time[0]) * 3600u +
                  (uint32_t)digit2(&time[3]) * 60u +
                  (uint32_t)digit2(&time[6]);
    tod_elapsed_s = 0;
}

static int tod_hour(void)
{
    return (int)(((tod_start_s + tod_elapsed_s) / 3600u) % 24u);
}

static int tod_doy(void)
{
    int doy = tod_start_doy + (int)((tod_start_s + tod_elapsed_s) / 86400u);
    while (doy > 365) doy -= 365;
    return doy;
}

/* ------------------------------------------------------------------
 * Small formatting helpers (no printf)
 * ------------------------------------------------------------------ */
static int put_uint(char *b, int n, uint32_t v)
{
    char tmp[10];
    int k = 0;
    do {
        tmp[k++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0u && k < 10);
    while (k > 0) b[n++] = tmp[--k];
    return n;
}

static int put_x10(char *b, int n, int32_t v)
{
    if (v < 0) { b[n++] = '-'; v = -v; }
    n = put_uint(b, n, (uint32_t)v / 10u);
    b[n++] = '.';
    b[n++] = (char)('0' + (uint32_t)v % 10u);
    return n;
}

static int32_t to_x10(float x)
{
    return (int32_t)(x * 10.0f + ((x >= 0.0f) ? 0.5f : -0.5f));
}

/* Sensor value in x10 units -> whole number, as in training (DHT11 is integer) */
static float whole(int16_t v_x10)
{
    int32_t v = v_x10;
    return (float)((v >= 0) ? (v + 5) / 10 : (v - 5) / 10);
}

/* "Next 1h: 27.4C 63%" */
static void show_forecast(int32_t t_x10, int32_t h_x10)
{
    char b[21] = "Next 1h: ";
    int n = 9;
    n = put_x10(b, n, t_x10);
    b[n++] = 'C';
    b[n++] = ' ';
    n = put_uint(b, n, (uint32_t)((h_x10 + 5) / 10));
    b[n++] = '%';
    b[n] = '\0';
    display_model(b);
}

int main(void)
{
    clock_init();
    tim2_init();
    led_init();
    uart_init();
    dht_init();
    display_init();
    tod_init();

    uart_print("\r\n# Weather station boot (DHT11 on PA3)\r\n");
    uart_print("# clock start: hour ");
    uart_print_int((int32_t)tod_hour());
    uart_print(", day of year ");
    uart_print_int((int32_t)tod_doy());
    uart_print("\r\n");

    /* Check the C network against Keras's outputs for the stored test
     * inputs, and time it. Error is printed in millionths. */
    uint32_t t0 = micros();
    float err_m = fc_self_test();
    uint32_t t_us = (micros() - t0) / FC_NUM_TESTS;
    uart_print("# model self-test: max error ");
    uart_print_int((int32_t)(err_m * 1000000.0f));
    uart_print("e-6, ");
    uart_print_int((int32_t)t_us);
    uart_print(" us per prediction\r\n");
    display_model("Model: ready");

    delay_ms(1500);                     /* DHT11 needs ~1 s after power-up */
    uart_print("ms,temp_x10,hum_x10,dht_err,pred_temp_x10,pred_hum_x10\r\n");

    DisplayData d = {0};
    uint32_t next = micros();
    uint32_t ms = 0;
    int heart = 0;
    int32_t pred_t_x10 = 0;
    int32_t pred_h_x10 = 0;

    while (1) {
        /* Wait for the next 5 s slot. Signed difference handles wrap-around. */
        while ((int32_t)(micros() - next) < 0) {}
        next += SAMPLE_PERIOD_MS * 1000u;

        /* Read, with one retry after 2 s (the DHT11's minimum interval) */
        int16_t t, h;
        int err = dht_read(&t, &h);
        if (err != DHT_OK) {
            delay_ms(2000);
            err = dht_read(&t, &h);
        }

        if (err == DHT_OK) {
            float p[FC_NUM_OUTPUTS];

            d.temp_x10 = t;
            d.hum_x10  = h;
            if (!d.valid || t < d.tmin_x10) d.tmin_x10 = t;
            if (!d.valid || t > d.tmax_x10) d.tmax_x10 = t;
            d.valid = 1;
            d.good++;

            /* Forecast 1 hour ahead from this reading and the time of day */
            fc_predict(whole(t), whole(h), tod_hour(), tod_doy(), p);
            pred_t_x10 = to_x10(p[0]);
            pred_h_x10 = to_x10(p[1]);
            show_forecast(pred_t_x10, pred_h_x10);
        } else {
            d.bad++;
        }
        d.error = (err != DHT_OK);

        heart = !heart;
        led_set(LED_HEART, heart);
        led_set(LED_DHT, d.error);

        display_update(&d);

        /* CSV line. After a failed read, the last good values are repeated
         * and dht_err shows the failure. */
        uart_print_int((int32_t)ms);  uart_putc(',');
        uart_print_int(d.temp_x10);   uart_putc(',');
        uart_print_int(d.hum_x10);    uart_putc(',');
        uart_print_int(err);          uart_putc(',');
        uart_print_int(pred_t_x10);   uart_putc(',');
        uart_print_int(pred_h_x10);
        uart_print("\r\n");

        ms += SAMPLE_PERIOD_MS;
        tod_elapsed_s += SAMPLE_PERIOD_MS / 1000u;
    }
}