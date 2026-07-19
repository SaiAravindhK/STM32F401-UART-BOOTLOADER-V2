/*
 * timer.c
 *
 * Implementation of the TIM2 PWM driver.
 */

#include "timer.h"
#include "stm32f401xe.h"

#define PRESCALER  (84)
#define ARR_VALUE  (1000)
#define PWM_MODE_1 (0x6U)

void timer_setup(void){
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN_Msk;

    TIM2->CR1 &= ~(TIM_CR1_CKD_Msk | TIM_CR1_CMS_Msk | TIM_CR1_DIR_Msk);

    TIM2->CCMR1 &= ~(TIM_CCMR1_CC1S_Msk | TIM_CCMR1_OC1M_Msk);
    TIM2->CCMR1 |= (PWM_MODE_1 << TIM_CCMR1_OC1M_Pos);

    TIM2->PSC = PRESCALER - 1;
    TIM2->ARR = ARR_VALUE - 1;

    TIM2->EGR |= TIM_EGR_UG;

    TIM2->CCER |= TIM_CCER_CC1E_Msk;

    TIM2->CR1 |= TIM_CR1_CEN_Msk;
}

void timer_pwm_set_duty_cycle(uint32_t duty_cycle){
    uint32_t ccr_value = ((ARR_VALUE * duty_cycle) / 100);
    TIM2->CCR1 = ccr_value;
}
