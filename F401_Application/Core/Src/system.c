/*
 * system.c
 *
 * Implementation of the core system lifecycle.
 */

#include "system.h"


void system_init(void) {
	system_clock_config_84mhz();
	systick_init_1ms();
}

void system_delay(uint64_t milliseconds) {
    uint64_t end_time = system_get_ticks() + milliseconds;
    while (system_get_ticks() < end_time) {
        // Spin
    }
}

void system_teardown(void) {
    SysTick->CTRL = 0x00000000;
    SysTick->LOAD = 0x00000000;
    SysTick->VAL  = 0x00000000;

    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY));

    RCC->CFGR = 0x00000000;
    RCC->CR &= ~(RCC_CR_HSEON | RCC_CR_CSSON | RCC_CR_PLLON);
    RCC->PLLCFGR = 0x24003010;
    RCC->CIR = 0x00000000;
}
