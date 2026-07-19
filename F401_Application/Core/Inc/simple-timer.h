/*
 * simple-timer.h
 *
 * Non-blocking software timer for bare-metal execution.
 * Relies on the SysTick hardware counter via system_get_ticks().
 */

#ifndef INC_SIMPLE_TIMER_H_
#define INC_SIMPLE_TIMER_H_

#include "common-defines.h"

/**
 * @brief Software timer instance structure.
 */
typedef struct simple_timer_t {
  uint64_t wait_time;
  uint64_t target_time;
  bool auto_reset;
  bool has_elapsed;
} simple_timer_t;

/**
 * @brief Initializes and starts a software timer.
 * @param timer      Pointer to the timer instance.
 * @param wait_time  Duration to wait in milliseconds.
 * @param auto_reset If true, the timer automatically restarts upon elapsed check.
 */
void simple_timer_setup(simple_timer_t* timer, uint64_t wait_time, bool auto_reset);

/**
 * @brief Non-blocking check to see if the timer has expired.
 * Includes drift-compensation math for perfectly periodic auto-reset timers.
 * @param timer Pointer to the timer instance.
 * @return True if the time has elapsed, false otherwise.
 */
bool simple_timer_has_elapsed(simple_timer_t* timer);

/**
 * @brief Forcefully restarts a timer using its existing configuration.
 * @param timer Pointer to the timer instance.
 */
void simple_timer_reset(simple_timer_t* timer);

#endif /* INC_SIMPLE_TIMER_H_ */
