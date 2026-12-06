/* I2C master in software (bit-banged), about 100 kHz.
 * Works on ANY two GPIO pins: the code drives them as open-drain outputs,
 * the same way the DHT11 driver drives its pin.
 * Every function returns 0 on success, -1 on failure (no ACK). */
#ifndef I2C_H
#define I2C_H

#include <stdint.h>

/* ---- Pins: the only 4 lines to change when moving the BMP280 -------------
 * Any free GPIO pins on any port. Example: PE4 = GPIOE and 4.             */
#define I2C_SCL_PORT  GPIOB
#define I2C_SCL_PIN   11
#define I2C_SDA_PORT  GPIOH
#define I2C_SDA_PIN   8
/* ------------------------------------------------------------------------ */

void i2c_init(void);
int  i2c_probe(uint8_t addr);
int  i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t val);
int  i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, uint32_t len);

/* Idle check: bit 0 = SCL high, bit 1 = SDA high. Both should be high. */
uint32_t i2c_line_state(void);

#endif