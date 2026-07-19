/*
 * timer.h
 *
 * Hardware timer driver for TIM2.
 * Configures Pulse Width Modulation (PWM) for peripheral control.
 */

#ifndef INC_TIMER_H_
#define INC_TIMER_H_

#include "common-defines.h"

/**
 * @brief Initializes TIM2 for PWM output on Channel 1.
 * Base frequency pipeline: System Clock (84 MHz) / Prescaler (84) / ARR (1000) = 1 kHz PWM.
 */
void timer_setup(void);

/**
 * @brief Dynamically adjusts the PWM duty cycle.
 * Calculates the exact Capture/Compare Register (CCR) value based on the Auto-Reload Register (ARR).
 * @param duty_cycle Percentage from 0 to 100.
 */
void timer_pwm_set_duty_cycle(uint32_t duty_cycle);

#endif /* INC_TIMER_H_ */
