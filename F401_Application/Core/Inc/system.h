/*
 * system.h
 *
 * Core system lifecycle management for the bootloader.
 * Handles hardware initialization, blocking delays, and safe silicon teardown.
 */

#ifndef INC_SYSTEM_H_
#define INC_SYSTEM_H_

#include "common-defines.h"
#include "rcc.h"
#include "systick.h"
#include "stm32f401xe.h"

/**
 * @brief Initializes the core hardware (84 MHz clock pipeline and 1ms SysTick).
 */
void system_init(void);

/**
 * @brief Blocking delay using the SysTick hardware timer.
 * @param milliseconds Duration to halt execution.
 */
void system_delay(uint64_t milliseconds);

/**
 * @brief Completely de-initializes system clocks and interrupts.
 * @warning This MUST be called immediately before jumping to the main application
 * to prevent rogue interrupts from triggering a Hard Fault in the new firmware.
 */
void system_teardown(void);

#endif /* INC_SYSTEM_H_ */
