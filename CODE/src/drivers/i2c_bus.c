#include "i2c_bus.h"
#include "config.h"
#include "pico/stdlib.h"
#include "hardware/i2c.h"

void i2c_bus_init(void) {
    i2c_init(I2C_PORT, I2C_BAUD);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);           /* weak backup; the sensor board has its own pull-ups */
    gpio_pull_up(I2C_SCL_PIN);
}
