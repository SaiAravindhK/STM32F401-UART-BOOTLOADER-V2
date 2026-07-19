/*
 * systick.c
 *
 * Implementation of the SysTick hardware timer and its core ISR.
 */

#include "systick.h"


static volatile uint64_t sys_tick_count = 0;

void systick_init_1ms(void) {
    SysTick->LOAD = 83999;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                    SysTick_CTRL_TICKINT_Msk |
                    SysTick_CTRL_ENABLE_Msk;
}

/**
 * @brief ARM Cortex-M SysTick Interrupt Service Routine.
 * Automatically triggered by the hardware every 1ms.
 */
void SysTick_Handler(void) {
    sys_tick_count++;
}

uint64_t system_get_ticks(void) {
    return sys_tick_count;
}
