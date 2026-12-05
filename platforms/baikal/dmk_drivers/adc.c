#include "bmcu_adc.h"
#include "bmcu_cru.h"
#include "bmcu_gpio.h"
#include "hal_adc.h"

static bool s_adc_inited = false;

void hal_adc_init(pin_t pin) {
    if (!s_adc_inited) {
        CRU_APB2_EnablePeriph(CRU_APB2_PERIPH_ADC0);

        ADC_InitStruct_TypeDef init;
        ADC_StructInit(&init);
        init.ConversionMode = ADC_CONV_SINGLE;
        init.SequencerScanMode = ADC_SEQ_SCAN_DISABLE;
        init.SequencerLength = ADC_SEQ_SCAN_LENGTH_1RANK;
        init.TriggerSource = ADC_TRIG_SOFTWARE;
        ADC_Init(ADC0, &init);
        ADC_Enable(ADC0);

        s_adc_inited = true;
    }

    uint8_t port = pin / 16;
    uint16_t mask = (uint16_t)(1U << (pin % 16));
    CRU_SetPinPull(port, mask, CRU_PIN_PULL_NONE);
}

uint16_t hal_adc_read(pin_t pin) {
    uint8_t ch = (uint8_t)(pin % 8);
    if (!s_adc_inited)
        hal_adc_init(pin);

    ADC_SetSequencerRanks(ADC0, ADC_RANK0, (ADC_Channels_TypeDef)ch);
    ADC_StartConversionSWStart(ADC0);

    uint32_t timeout = 10000;
    while (!ADC_IsActiveFlag_EOC(ADC0) && --timeout)
        ;

    return ADC_ReadConversionData12(ADC0);
}
