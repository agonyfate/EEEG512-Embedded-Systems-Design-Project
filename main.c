/* Weather station: DHT11 temperature and humidity on STM32F407 (MCBSTM32F400).
 *
 * Register-level, no HAL. Modules:
 *   board    clock (16 MHz HSI), microsecond timer TIM2, LEDs PH6 / PH7
 *   uart     text output: USART2 TX on PA2 and the ULINK printf viewer (SWO)
 *   dht11    DHT11 driver, data pin PA3 (set in dht11.c)
 *   display  readings on the board's LCD (Keil GLCD driver)
 *   weather  hourly averages -> 12 x 2 model input (degC, %)
 *   model    the trained 1D-CNN in plain C (weights in model_weights.h)
 *
 * Every 5 s: read the DHT11, update the LCD and LEDs, print one CSV line.
 * Every hour: store the hourly average. Once 12 hours are stored, run the
 * model every hour and show the forecast for the next 3 hours.
 * CSV columns:  ms, temp_x10, hum_x10, dht_err
 *   253 = 25.3 degC, 670 = 67.0 %RH, dht_err 0 = OK (codes in dht11.h)
 */
#include <stdint.h>
#include "board.h"
#include "uart.h"
#include "dht11.h"
#include "display.h"
#include "weather.h"
#include "model.h"

#if MODEL_T != WIN_HOURS || MODEL_F != N_FEATURES
#error "model_weights.h does not match weather.h (window length or feature count)"
#endif

#define SAMPLE_PERIOD_MS   5000u
#define SAMPLES_PER_HOUR   ((AGGREGATE_SECONDS * 1000u) / SAMPLE_PERIOD_MS)

#ifndef MODEL_PLACEHOLDER
/* "Model: 3/12 h data" */
static void show_window_status(uint32_t hours)
{
    char b[21] = "Model: ";
    int n = 7;
    if (hours >= 10) b[n++] = (char)('0' + hours / 10);
    b[n++] = (char)('0' + hours % 10);
    const char *rest = "/12 h data";
    while (*rest) b[n++] = *rest++;
    b[n] = '\0';
    display_model(b);
}
#endif

static void print_pct(float p)
{
    uart_print_int((int32_t)(p * 100.0f + 0.5f));
    uart_putc('%');
}

int main(void)
{
    clock_init();
    tim2_init();
    led_init();
    uart_init();
    dht_init();
    display_init();

    uart_print("\r\n# Weather station boot (DHT11 on PA3)\r\n");

    /* Check the C network against Keras's outputs for the stored test
     * windows, and time it. Error is printed in millionths. */
    uint32_t t0 = micros();
    float err_m = model_selftest();
    uint32_t t_us = (micros() - t0) / MODEL_N_TESTS;
    uart_print("# model self-test: max error ");
    uart_print_int((int32_t)(err_m * 1000000.0f));
    uart_print("e-6, ");
    uart_print_int((int32_t)t_us);
    uart_print(" us per prediction\r\n");
#ifdef MODEL_PLACEHOLDER
    uart_print("# WARNING: model_weights.h is the placeholder, not the trained model\r\n");
    display_model("Model: placeholder");
#else
    show_window_status(0);
#endif

    delay_ms(1500);                     /* DHT11 needs ~1 s after power-up */
    uart_print("ms,temp_x10,hum_x10,dht_err\r\n");

    DisplayData d = {0};
    uint32_t next = micros();
    uint32_t ms = 0;
    int heart = 0;
    uint32_t n_this_hour = 0;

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
            d.temp_x10 = t;
            d.hum_x10  = h;
            if (!d.valid || t < d.tmin_x10) d.tmin_x10 = t;
            if (!d.valid || t > d.tmax_x10) d.tmax_x10 = t;
            d.valid = 1;
            d.good++;
            weather_add(t, h);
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
        uart_print_int(err);
        uart_print("\r\n");

        ms += SAMPLE_PERIOD_MS;

        /* --- End of the hour --- */
        if (++n_this_hour >= SAMPLES_PER_HOUR) {
            n_this_hour = 0;
            HourSample hs = weather_close_hour();
            uart_print("# hour avg: ");
            uart_print_int(hs.temp_x10);  uart_putc(',');
            uart_print_int(hs.hum_x10);
            uart_print("  window ");
            uart_print_int((int32_t)weather_hours());
            uart_print("/12\r\n");

            float in[WIN_HOURS][N_FEATURES];
            if (weather_model_input(in)) {
                model_scale(in);                    /* training mean / std */
                float p[D2_N];
                int c = model_predict(in, p);
                uart_print("# next 3 h: ");
                uart_print(model_class_name(c));
                uart_print("  (stable ");   print_pct(p[CLASS_STABLE]);
                uart_print(", rain ");      print_pct(p[CLASS_RAIN]);
                uart_print(", clearing ");  print_pct(p[CLASS_CLEARING]);
                uart_print(")\r\n");
#ifndef MODEL_PLACEHOLDER
                char b[21] = "Next 3h: ";
                const char *name = model_class_name(c);
                int k = 9;
                while (*name && k < 20) b[k++] = *name++;
                b[k] = '\0';
                display_model(b);
#endif
            } else {
#ifndef MODEL_PLACEHOLDER
                show_window_status(weather_hours());
#endif
            }
        }
    }
}