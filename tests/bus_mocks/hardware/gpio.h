#pragma once
#define GPIO_FUNC_I2C 1
#define GPIO_FUNC_SPI 2
void gpio_set_function(unsigned pin, unsigned fn);
void gpio_pull_up(unsigned pin);
