#include "rcc.h"
#include "stm32f401xe.h"
#include "systick.h"
#include "timer.h"
#include "uart.h"


#define BOOTLOADER_SIZE (0x8000U)


// This must be volatile because the hardware changes it in the background
volatile uint32_t ms_ticks = 0;

static void vector_setup(void){
	SCB->VTOR = FLASH_BASE+BOOTLOADER_SIZE;
}

void gpio_setup(void){
	// 3. Enable GPIOA Clock and set PA5 (LED) to Output Mode
	    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;

	    GPIOA->MODER &= ~(0x3 << GPIO_MODER_MODER5_Pos);
	    GPIOA->MODER |= (0x2 << GPIO_MODER_MODER5_Pos);
	    GPIOA->AFR[0] &= ~(0xF << GPIO_AFRL_AFSEL5_Pos);
	    GPIOA->AFR[0] |= (0x1 <<GPIO_AFRL_AFSEL5_Pos);

	    // 2. Clear MODER bits for both PA2 and PA3
	    GPIOA->MODER &= ~((0x3 << GPIO_MODER_MODER2_Pos) | (0x3 << GPIO_MODER_MODER3_Pos));

	    // 3. Set both PA2 and PA3 to Alternate Function Mode (Binary 10 = 0x2)
	    GPIOA->MODER |= ((0x2 << GPIO_MODER_MODER2_Pos) | (0x2 << GPIO_MODER_MODER3_Pos));

	    // 4. Clear Alternate Function bits for PA2 and PA3 in AFRL (AFR[0])
	    GPIOA->AFR[0] &= ~((0xF << GPIO_AFRL_AFSEL2_Pos) | (0xF << GPIO_AFRL_AFSEL3_Pos));

	    // 5. Set both to AF7 (0x7) to connect them to the USART2 hardware
	    GPIOA->AFR[0] |= ((0x7 << GPIO_AFRL_AFSEL2_Pos) | (0x7 << GPIO_AFRL_AFSEL3_Pos));


}
int main(void) {
	vector_setup();
    system_clock_config_84mhz();
    systick_init_1ms();
    gpio_setup();
    timer_setup();
    uart_setup();

    uint32_t duty_cycle = 0;
    timer_pwm_set_duty_cycle(duty_cycle);

    uint32_t start_time = system_get_ticks();

    while(1) {
    	if((system_get_ticks()-start_time)>=10){
    		duty_cycle+=1;
    		if(duty_cycle >100){
    			duty_cycle=0;
    		}
    		 timer_pwm_set_duty_cycle(duty_cycle);
    		start_time=system_get_ticks();
    	}

    	while (uart_data_available()) {
    		uint8_t data = uart_read_byte();
    	    uart_write_byte(data + 1);
    	    }

    }
}


