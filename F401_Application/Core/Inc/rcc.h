/*
 * rcc.h
 *
 * Reset and Clock Control (RCC) driver for the STM32F401RE.
 * Handles system clock pipeline configuration.
 */

#ifndef INC_RCC_H_
#define INC_RCC_H_

#include "stm32f401xe.h"
/**
 * @brief Configures the system clock to run at the absolute maximum 84 MHz.
 * * Pipeline: 16 MHz HSI -> /8 (M) -> x168 (N) -> /4 (P) = 84 MHz SYSCLK.
 * Configures Flash latency to 2 Wait States to prevent read faults at high speeds.
 * AHB = 84 MHz, APB1 = 42 MHz, APB2 = 84 MHz.
 */
void system_clock_config_84mhz(void);

#endif /* INC_RCC_H_ */
