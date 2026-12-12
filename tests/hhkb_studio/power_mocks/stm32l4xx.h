#pragma once
#include <stdint.h>
// Register model for sequencing tests only. Bit values are local to this model.
typedef struct { uint32_t CSR, APB1ENR1, CCIPR, CR, CFGR, IER, ICR, ARR, ISR, KR, SCR, CR1, CTRL, SR, CNT, ICSR; uint32_t ISER[3], ISPR[3]; } Registers;
extern Registers rcc, lptim, iwdg, pwr, scb, systick, tim6, nvic, usart2, i2c1;
#define RCC (&rcc)
#define LPTIM1 (&lptim)
#define IWDG (&iwdg)
#define PWR (&pwr)
#define SCB (&scb)
#define SysTick (&systick)
#define TIM6 (&tim6)
#define NVIC (&nvic)
enum { LPTIM1_IRQn=65, TIM6_DAC_IRQn=54 };
#define RCC_CSR_LSION 1U
#define RCC_CSR_LSIRDY 2U
#define RCC_APB1ENR1_LPTIM1EN 1U
#define RCC_APB1ENR1_USBFSEN 2U
#define RCC_CCIPR_LPTIM1SEL 3U
#define RCC_CCIPR_LPTIM1SEL_0 1U
#define LPTIM_CFGR_PRESC_Pos 9U
#define LPTIM_IER_ARRMIE 2U
#define LPTIM_CR_ENABLE 1U
#define LPTIM_CR_CNTSTRT 4U
#define LPTIM_ICR_ARROKCF 16U
#define LPTIM_ICR_ARRMCF 2U
#define LPTIM_ISR_ARROK 16U
#define PWR_SCR_CWUF 31U
#define PWR_CR1_LPMS 7U
#define PWR_CR1_LPMS_STOP2 2U
#define SCB_SCR_SLEEPDEEP_Msk 4U
#define SCB_ICSR_PENDSTSET_Msk (1UL<<26)
#define SCB_ICSR_PENDSVSET_Msk (1UL<<28)
#define TIM_CR1_CEN 1U
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t);
void __WFI(void);
#define __DSB() ((void)0)
#define __ISB() ((void)0)
void NVIC_SetPriority(unsigned, unsigned);
static inline void NVIC_EnableIRQ(unsigned n) { nvic.ISER[n/32] |= 1UL<<(n%32); }
static inline void NVIC_DisableIRQ(unsigned n) { nvic.ISER[n/32] &= ~(1UL<<(n%32)); }
static inline void NVIC_ClearPendingIRQ(unsigned n) { nvic.ISPR[n/32] &= ~(1UL<<(n%32)); }
static inline void NVIC_SetPendingIRQ(unsigned n) { nvic.ISPR[n/32] |= 1UL<<(n%32); }
static inline uint32_t NVIC_GetEnableIRQ(unsigned n) { return (nvic.ISER[n/32]>>(n%32))&1U; }

#define USART2 (&usart2)
#define I2C1 (&i2c1)
#define USART_ISR_TC 64U
#define I2C_ISR_BUSY 32768U
