/*
 * systick.h
 *
 * Bare-metal SysTick driver for the STM32F401RE.
 * Provides a 1-millisecond resolution hardware timebase.
 */

#ifndef INC_SYSTICK_H_
#define INC_SYSTICK_H_

#include "stm32f401xe.h"
#include "common-defines.h"


/**
 * @brief Configures the ARM Cortex-M SysTick timer to fire an interrupt every 1ms.
 * @warning Assumes an 84 MHz system clock. The reload register is hardcoded to 83,999.
 */
void systick_init_1ms(void);

/**
 * @brief Retrieves the current system uptime in milliseconds.
 * @return 64-bit tick count representing milliseconds since boot.
 */
uint64_t system_get_ticks(void);

#endif /* INC_SYSTICK_H_ */
