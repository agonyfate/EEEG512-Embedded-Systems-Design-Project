/* DHT11 temperature and humidity sensor, one-wire protocol on PA11. */
#ifndef DHT11_H
#define DHT11_H

#include <stdint.h>

#define DHT_OK            0
#define DHT_ERR_NO_REPLY  1    /* sensor did not answer: wiring or power */
#define DHT_ERR_TIMEOUT   2    /* a bit took too long: timing problem    */
#define DHT_ERR_CHECKSUM  3    /* data corrupted                          */

void dht_init(void);

/* Takes about 25 ms. Call at most once every 2 s.
 * temp_x10: 0.1 degC units (253 = 25.3 degC)
 * hum_x10:  0.1 %RH units  (740 = 74.0 %)          */
int  dht_read(int16_t *temp_x10, int16_t *hum_x10);

#endif
