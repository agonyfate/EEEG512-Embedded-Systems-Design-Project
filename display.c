/* LCD layout (320 x 240 pixels, 16 x 24 font = 20 columns x 10 lines):
 *
 *   line 0   Weather Station        (title bar)
 *   line 1   Next 3h: Rain/Storm    (model forecast, or how much data it has)
 *   line 2   Temperature
 *   line 3     25.8 C
 *   line 4   Humidity
 *   line 5     67.0 %
 *   line 6   [humidity bar graph]
 *   line 7   Min 24.9  Max 27.1
 *   line 8   Sensor: OK
 *   line 9   Good 120  Fail 0
 */
#include "display.h"
#include "GLCD.h"

#define FONT_BIG   1          /* 0 = 6x8 font, 1 = 16x24 font  */
#define COLS       20         /* characters per line, big font */
#define LINE_H     24         /* pixels per line, big font     */

/* RGB565 colours */
#define COL_BLACK   0x0000
#define COL_WHITE   0xFFFF
#define COL_NAVY    0x000F
#define COL_YELLOW  0xFFE0
#define COL_GREEN   0x07E0
#define COL_RED     0xF800
#define COL_CYAN    0x07FF

/* "253" -> "25.3", "-35" -> "-3.5". Returns the number of characters. */
static int fmt_x10(char *out, int16_t v)
{
    char tmp[8];
    int n = 0, i = 0;
    int32_t a = v;

    if (a < 0) {
        out[n++] = '-';
        a = -a;
    }
    int32_t whole = a / 10;
    do {
        tmp[i++] = (char)('0' + (whole % 10));
        whole /= 10;
    } while (whole);
    while (i) {
        out[n++] = tmp[--i];
    }
    out[n++] = '.';
    out[n++] = (char)('0' + (a % 10));
    return n;
}

static int fmt_u32(char *out, uint32_t v)
{
    char tmp[11];
    int n = 0, i = 0;
    do {
        tmp[i++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v);
    while (i) {
        out[n++] = tmp[--i];
    }
    return n;
}

static int put_str(char *out, const char *s)
{
    int n = 0;
    while (s[n]) {
        out[n] = s[n];
        n++;
    }
    return n;
}

/* Pads to a full line so old, longer text is overwritten (no flicker) */
static void show_line(unsigned int ln, char *buf, int n)
{
    while (n < COLS) {
        buf[n++] = ' ';
    }
    buf[COLS] = '\0';
    GLCD_DisplayString(ln, 0, FONT_BIG, (unsigned char *)buf);
}

void display_init(void)
{
    GLCD_Init();
    GLCD_Clear(COL_BLACK);

    GLCD_SetBackColor(COL_NAVY);
    GLCD_SetTextColor(COL_WHITE);
    GLCD_DisplayString(0, 0, FONT_BIG, (unsigned char *)"  Weather Station   ");

    GLCD_SetBackColor(COL_BLACK);
    GLCD_SetTextColor(COL_YELLOW);
    GLCD_DisplayString(2, 0, FONT_BIG, (unsigned char *)"Temperature");
    GLCD_DisplayString(4, 0, FONT_BIG, (unsigned char *)"Humidity");

    GLCD_SetTextColor(COL_WHITE);
    GLCD_DisplayString(3, 0, FONT_BIG, (unsigned char *)"  waiting...");
}

void display_update(const DisplayData *d)
{
    char b[COLS + 1];
    int n;

    GLCD_SetBackColor(COL_BLACK);

    if (d->valid) {
        GLCD_SetTextColor(COL_WHITE);

        n = put_str(b, "  ");
        n += fmt_x10(b + n, d->temp_x10);
        n += put_str(b + n, " C");
        show_line(3, b, n);

        n = put_str(b, "  ");
        n += fmt_x10(b + n, d->hum_x10);
        n += put_str(b + n, " %");
        show_line(5, b, n);

        /* Humidity bar: GLCD_Bargraph takes a value from 0 to 1024 */
        int32_t h = d->hum_x10;
        if (h < 0)    h = 0;
        if (h > 1000) h = 1000;
        GLCD_SetTextColor(COL_CYAN);
        GLCD_Bargraph(16, 6 * LINE_H + 4, 288, 16, (unsigned int)((h * 1024) / 1000));

        GLCD_SetTextColor(COL_WHITE);
        n = put_str(b, "Min ");
        n += fmt_x10(b + n, d->tmin_x10);
        n += put_str(b + n, "  Max ");
        n += fmt_x10(b + n, d->tmax_x10);
        show_line(7, b, n);
    }

    if (d->error) {
        GLCD_SetTextColor(COL_RED);
        n = put_str(b, "Sensor: ERROR");
    } else {
        GLCD_SetTextColor(COL_GREEN);
        n = put_str(b, "Sensor: OK");
    }
    show_line(8, b, n);

    GLCD_SetTextColor(COL_WHITE);
    n = put_str(b, "Good ");
    n += fmt_u32(b + n, d->good);
    n += put_str(b + n, "  Fail ");
    n += fmt_u32(b + n, d->bad);
    show_line(9, b, n);
}

void display_model(const char *text)
{
    char b[COLS + 1];
    int n = 0;
    while (text[n] && n < COLS) {
        b[n] = text[n];
        n++;
    }
    GLCD_SetBackColor(COL_BLACK);
    GLCD_SetTextColor(COL_CYAN);
    show_line(1, b, n);
}