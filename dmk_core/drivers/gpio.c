#include "hal_gpio.h"

__attribute__((weak)) void hal_gpio_init(pin_t gpio) {
    (void)gpio;
}
__attribute__((weak)) void hal_gpio_set_dir(pin_t gpio, bool is_output) {
    (void)gpio;
    (void)is_output;
}
__attribute__((weak)) void hal_gpio_pull_down(pin_t gpio) {
    (void)gpio;
}
__attribute__((weak)) void hal_gpio_pull_up(pin_t gpio) {
    (void)gpio;
}
__attribute__((weak)) void hal_sleep_us(uint32_t us) {
    (void)us;
}
__attribute__((weak)) void platform_init(void) {}
__attribute__((weak)) void platform_system_reset(void) {
    for (;;) {
    }
}
__attribute__((weak)) void platform_bootloader_jump(void) {}
