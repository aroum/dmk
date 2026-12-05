#include "MDR32FxQI_adc.h"
#include "MDR32FxQI_port.h"
#include "MDR32FxQI_rst_clk.h"
#include "hal_adc.h"

static bool s_adc_inited = false;

static inline uint8_t get_milandr_channel(pin_t pin) {
    if (pin >= PD0 && pin <= (PD0 + 7)) {
        return (uint8_t)(pin - PD0);
    }
    if (pin <= 7) {
        return (uint8_t)pin;
    }
    return 0xFF;
}

void hal_adc_init(pin_t pin) {
    uint8_t ch = get_milandr_channel(pin);
    if (ch == 0xFF)
        return;

    if (!s_adc_inited) {
        RST_CLK_PCLKcmd(RST_CLK_PCLK_ADC | RST_CLK_PCLK_PORTD, ENABLE);

        ADC_InitTypeDef sADC;
        ADC_StructInit(&sADC);
        ADC_Init(&sADC);

        ADCx_InitTypeDef sADCx;
        ADCx_StructInit(&sADCx);
        sADCx.ADC_ClockSource = ADC_CLOCK_SOURCE_CPU;
        sADCx.ADC_SamplingMode = ADC_SAMPLING_MODE_SINGLE_CONV;
        sADCx.ADC_ChannelSwitching = ADC_CH_SWITCHING_Disable;
        ADC1_Init(&sADCx);

        ADC1_Cmd(ENABLE);
        s_adc_inited = true;
    }

    PORT_InitTypeDef init;
    PORT_StructInit(&init);
    init.PORT_Pin = (1 << ch);
    init.PORT_OE = PORT_OE_IN;
    init.PORT_MODE = PORT_MODE_ANALOG;
    init.PORT_FUNC = PORT_FUNC_PORT;
    PORT_Init(MDR_PORTD, &init);
}

uint16_t hal_adc_read(pin_t pin) {
    uint8_t ch = get_milandr_channel(pin);
    if (ch == 0xFF)
        return 0;

    if (!s_adc_inited) {
        hal_adc_init(pin);
    }

    ADC1_SetChannel((ADCx_Channel_Number)ch);
    ADC1_Start();

    uint32_t timeout = 10000;
    while (ADC1_GetFlagStatus(ADC1_FLAG_END_OF_CONVERSION) == RESET && --timeout)
        ;

    return (uint16_t)(ADC1_GetResult() & 0x0FFF);
}
