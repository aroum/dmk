#include "hal_adc.h"
#include "nrf_gpio.h"
#include "nrf_saadc.h"

static bool s_adc_inited = false;

static inline nrf_saadc_input_t get_nrf_input(pin_t pin) {
    switch (pin) {
    case P0_02:
        return NRF_SAADC_INPUT_AIN0;
    case P0_03:
        return NRF_SAADC_INPUT_AIN1;
    case P0_04:
        return NRF_SAADC_INPUT_AIN2;
    case P0_05:
        return NRF_SAADC_INPUT_AIN3;
    case P0_28:
        return NRF_SAADC_INPUT_AIN4;
    case P0_29:
        return NRF_SAADC_INPUT_AIN5;
    case P0_30:
        return NRF_SAADC_INPUT_AIN6;
    case P0_31:
        return NRF_SAADC_INPUT_AIN7;
    default:
        if (pin < 8)
            return (nrf_saadc_input_t)(pin + 1);
        return NRF_SAADC_INPUT_DISABLED;
    }
}

void hal_adc_init(pin_t pin) {
    nrf_saadc_input_t ain = get_nrf_input(pin);
    if (ain == NRF_SAADC_INPUT_DISABLED)
        return;

    if (!s_adc_inited) {
        nrf_saadc_enable();
        nrf_saadc_resolution_set(NRF_SAADC_RESOLUTION_12BIT);
        s_adc_inited = true;
    }
}

uint16_t hal_adc_read(pin_t pin) {
    nrf_saadc_input_t ain = get_nrf_input(pin);
    if (ain == NRF_SAADC_INPUT_DISABLED)
        return 0;

    if (!s_adc_inited) {
        hal_adc_init(pin);
    }

    nrf_saadc_channel_config_t config = {.resistor_p = NRF_SAADC_RESISTOR_DISABLED,
                                         .resistor_n = NRF_SAADC_RESISTOR_DISABLED,
                                         .gain = NRF_SAADC_GAIN1_6,
                                         .reference = NRF_SAADC_REFERENCE_INTERNAL,
                                         .acq_time = NRF_SAADC_ACQTIME_10US,
                                         .mode = NRF_SAADC_MODE_SINGLE_ENDED,
                                         .burst = NRF_SAADC_BURST_DISABLED,
                                         .pin_p = ain,
                                         .pin_n = NRF_SAADC_INPUT_DISABLED};
    nrf_saadc_channel_init(0, &config);

    nrf_saadc_value_t sample_val = 0;
    nrf_saadc_buffer_init(&sample_val, 1);

    nrf_saadc_task_trigger(NRF_SAADC_TASK_START);
    uint32_t timeout = 10000;
    while (!nrf_saadc_event_check(NRF_SAADC_EVENT_STARTED) && --timeout)
        ;
    nrf_saadc_event_clear(NRF_SAADC_EVENT_STARTED);

    nrf_saadc_task_trigger(NRF_SAADC_TASK_SAMPLE);
    timeout = 10000;
    while (!nrf_saadc_event_check(NRF_SAADC_EVENT_END) && --timeout)
        ;
    nrf_saadc_event_clear(NRF_SAADC_EVENT_END);

    nrf_saadc_task_trigger(NRF_SAADC_TASK_STOP);
    timeout = 10000;
    while (!nrf_saadc_event_check(NRF_SAADC_EVENT_STOPPED) && --timeout)
        ;
    nrf_saadc_event_clear(NRF_SAADC_EVENT_STOPPED);

    if (sample_val < 0)
        sample_val = 0;
    if (sample_val > 4095)
        sample_val = 4095;
    return (uint16_t)sample_val;
}
