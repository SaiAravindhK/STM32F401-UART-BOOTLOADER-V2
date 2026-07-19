/*
 * rcc.c
 *
 * Implementation of the bare-metal RCC driver.
 */


#include "rcc.h"

void system_clock_config_84mhz(void) {
    FLASH->ACR |= FLASH_ACR_PRFTEN;
    FLASH->ACR &= ~FLASH_ACR_LATENCY;
    FLASH->ACR |= FLASH_ACR_LATENCY_2WS;

    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1;
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV2;
    RCC->CFGR |= RCC_CFGR_PPRE2_DIV1;

    RCC->PLLCFGR &= ~(RCC_PLLCFGR_PLLM | RCC_PLLCFGR_PLLN |
                      RCC_PLLCFGR_PLLP | RCC_PLLCFGR_PLLSRC |
                      RCC_PLLCFGR_PLLQ);

    RCC->PLLCFGR |= (8U << RCC_PLLCFGR_PLLM_Pos) |
                    (168U << RCC_PLLCFGR_PLLN_Pos) |
                    (1U << RCC_PLLCFGR_PLLP_Pos) |
                    RCC_PLLCFGR_PLLSRC_HSI |
                    (7U << RCC_PLLCFGR_PLLQ_Pos);

    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));

    RCC->CFGR &= ~RCC_CFGR_SW;
    RCC->CFGR |= RCC_CFGR_SW_PLL;

    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);
}
