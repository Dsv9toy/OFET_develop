/* Реализация ofet_hw.h на HAL для платы OFET (STM32F407ZET6). */
#ifndef OFET_HW_STM32_H
#define OFET_HW_STM32_H

#include <stdint.h>

/* Запустить АЦП (TIM3 -> ADC3 -> DMA). Вызывать после MX_ADC3_Init и MX_TIM3_Init. */
void hw_stm32_start_adc(void);

/* Отладочная печать в UART (USART6, 115200), формат как у printf */
void dbg_printf(const char *fmt, ...);

/* Диагностика I2C в UART (раз в 2 с, только если были ошибки). Вызывать в главном цикле. */
void hw_stm32_i2c_report(void);

#endif
