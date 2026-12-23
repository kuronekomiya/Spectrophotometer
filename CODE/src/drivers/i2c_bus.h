/*
 * i2c_bus.h - I2C0 on GP20/GP21 for the AS7343 sensor. The sensor is the
 * only I2C device now (the screen moved to SPI1).
 */
#ifndef I2C_BUS_H
#define I2C_BUS_H
void i2c_bus_init(void);        /* i2c0 at I2C_BAUD on the sensor pins */
#endif
