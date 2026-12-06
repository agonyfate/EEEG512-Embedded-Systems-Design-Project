/* Software I2C. Only GPIO registers are used, no I2C peripheral.
 *
 * I2C basics:
 *   - Two wires, SCL (clock) and SDA (data), both pulled up to 3.3 V.
 *   - A device never drives a line high. It either pulls it low or lets go,
 *     and the pull-up brings it high. That is why the pins are open drain.
 *   - Data may change only while SCL is low. The receiver reads it while
 *     SCL is high.
 *   - START = SDA falls while SCL is high. STOP = SDA rises while SCL is high.
 *   - After every byte, the receiver pulls SDA low for one clock (ACK).
 */
#include "stm32f4xx.h"
#include "i2c.h"
#include "board.h"

#define HALF_US  20u      /* half a clock period: ~100 kHz */

/* GPIO ports are 0x400 apart and their clock bits in AHB1ENR are 0, 1, 2...
 * in the same order, so the bit number is the distance from GPIOA / 0x400. */
#define PORT_INDEX(port)  (((uint32_t)(port) - GPIOA_BASE) / 0x400UL)

#ifndef SCL_HIGH         /* (lets a PC test replace these with a simulator) */
#define SCL_HIGH()  (I2C_SCL_PORT->BSRR = (1UL << I2C_SCL_PIN))          /* let go */
#define SCL_LOW()   (I2C_SCL_PORT->BSRR = (1UL << (I2C_SCL_PIN + 16)))
#define SDA_HIGH()  (I2C_SDA_PORT->BSRR = (1UL << I2C_SDA_PIN))          /* let go */
#define SDA_LOW()   (I2C_SDA_PORT->BSRR = (1UL << (I2C_SDA_PIN + 16)))
#define SCL_READ()  ((I2C_SCL_PORT->IDR >> I2C_SCL_PIN) & 1UL)
#define SDA_READ()  ((I2C_SDA_PORT->IDR >> I2C_SDA_PIN) & 1UL)
#endif

static void pin_setup(GPIO_TypeDef *port, uint32_t pin)
{
    RCC->AHB1ENR  |= (1UL << PORT_INDEX(port));          /* port clock on */
    port->BSRR     = (1UL << pin);                        /* start released */
    port->OTYPER  |= (1UL << pin);                        /* open drain     */
    port->PUPDR    = (port->PUPDR & ~(3UL << (pin * 2))) | (1UL << (pin * 2));
    port->MODER    = (port->MODER & ~(3UL << (pin * 2))) | (1UL << (pin * 2));
}

/* Let SCL go high. A slow device may hold it low for a while
 * ("clock stretching"), so wait until it really is high. */
static void scl_release(void)
{
    uint32_t t0 = micros();
    SCL_HIGH();
    while (!SCL_READ() && (micros() - t0) < 1000u) {}
    delay_us(HALF_US);
}

static void start(void)                  /* also works as a repeated START */
{
    SDA_HIGH();
    delay_us(HALF_US);
    scl_release();
    SDA_LOW();                           /* SDA falls while SCL is high */
    delay_us(HALF_US);
    SCL_LOW();
    delay_us(HALF_US);
}

static void stop(void)
{
    SDA_LOW();
    delay_us(HALF_US);
    scl_release();
    SDA_HIGH();                          /* SDA rises while SCL is high */
    delay_us(HALF_US);
}

/* Send one byte, most significant bit first. Returns 1 if ACKed. */
static int write_byte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        if (b & (1u << i)) {
            SDA_HIGH();
        } else {
            SDA_LOW();
        }
        delay_us(HALF_US);
        scl_release();                   /* device reads the bit now */
        SCL_LOW();
    }
    SDA_HIGH();                          /* let the device drive ACK */
    delay_us(HALF_US);
    scl_release();
    int ack = (SDA_READ() == 0);
    SCL_LOW();
    delay_us(HALF_US);
    return ack;
}

/* Read one byte. ack = 1 asks for more bytes, 0 ends the read. */
static uint8_t read_byte(int ack)
{
    uint8_t b = 0;
    SDA_HIGH();                          /* the device drives SDA */
    for (int i = 0; i < 8; i++) {
        delay_us(HALF_US);
        scl_release();
        b = (uint8_t)((b << 1) | (SDA_READ() ? 1u : 0u));
        SCL_LOW();
    }
    if (ack) {
        SDA_LOW();
    } else {
        SDA_HIGH();
    }
    delay_us(HALF_US);
    scl_release();
    SCL_LOW();
    SDA_HIGH();
    delay_us(HALF_US);
    return b;
}

void i2c_init(void)
{
    pin_setup(I2C_SCL_PORT, I2C_SCL_PIN);
    pin_setup(I2C_SDA_PORT, I2C_SDA_PIN);
    delay_us(100);

    /* 9 clock pulses free a device that was left half-way through a byte
     * (for example after a reset in the middle of a transfer), then STOP. */
    for (int i = 0; i < 9; i++) {
        SCL_LOW();
        delay_us(HALF_US);
        scl_release();
    }
    stop();
}

uint32_t i2c_line_state(void)
{
    uint32_t st = 0;
    if (SCL_READ()) st |= 1u;
    if (SDA_READ()) st |= 2u;
    return st;
}

int i2c_probe(uint8_t addr)
{
    start();
    int ack = write_byte((uint8_t)(addr << 1));
    stop();
    return ack ? 0 : -1;
}

int i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t val)
{
    start();
    int ok = write_byte((uint8_t)(addr << 1)) &&
             write_byte(reg) &&
             write_byte(val);
    stop();
    return ok ? 0 : -1;
}

int i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, uint32_t len)
{
    start();
    if (!write_byte((uint8_t)(addr << 1)) || !write_byte(reg)) {
        stop();
        return -1;
    }
    start();                                         /* repeated START */
    if (!write_byte((uint8_t)((addr << 1) | 1u))) {  /* address + read */
        stop();
        return -1;
    }
    for (uint32_t i = 0; i < len; i++) {
        buf[i] = read_byte(i + 1 < len);             /* NACK the last byte */
    }
    stop();
    return 0;
}