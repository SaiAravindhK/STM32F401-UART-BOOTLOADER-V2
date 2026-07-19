/*
 * uart.c
 *
 * Implementation of the interrupt-driven UART driver.
 */

#include "uart.h"
#include "ring-buffer.h"

#define APB1_CLK  (42000000U)
#define BAUD_RATE (115200U)
#define RING_BUFFER_SIZE (128U) // MUST be a power of 2 for bitwise masking

static ring_buffer_t rb = {0};
static uint8_t data_buffer[RING_BUFFER_SIZE] = {0};

void USART2_IRQHandler(void) {
    if ((USART2->SR & USART_SR_RXNE) || (USART2->SR & USART_SR_ORE)) {
        /* * Silicon Rule: Reading the DR register automatically clears both
         * the RXNE flag and the ORE (Overrun) flag in the hardware.
         */
        uint8_t byte = (uint8_t)(USART2->DR & 0xFF);
        ring_buffer_write(&rb, byte);
    }
}

void uart_setup(void) {
    ring_buffer_setup(&rb, data_buffer, RING_BUFFER_SIZE);

    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    USART2->CR1 &= ~USART_CR1_UE;
    USART2->CR1 &= ~USART_CR1_M;
    USART2->CR1 &= ~USART_CR1_PCE;
    USART2->CR2 &= ~USART_CR2_STOP;
    USART2->CR3 &= ~(USART_CR3_CTSE | USART_CR3_RTSE);

    USART2->BRR = (APB1_CLK + (BAUD_RATE / 2)) / BAUD_RATE;

    USART2->CR1 |= (USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE);

    NVIC_EnableIRQ(USART2_IRQn);
    USART2->CR1 |= USART_CR1_UE;
}

void uart_teardown(void) {
    /*
     * Safety Rule: Disable the NVIC interrupt BEFORE shutting down the peripheral.
     * Shutting down while an interrupt is firing will hang the CPU.
     */
    NVIC_DisableIRQ(USART2_IRQn);

    USART2->CR1 = 0x00000000;
    USART2->CR2 = 0x00000000;
    USART2->CR3 = 0x00000000;
    USART2->BRR = 0x00000000;

    /*
     * Safety Rule: Disabling the clock must be the absolute LAST step.
     * Writing to any USART register after this line is physically ignored by the silicon.
     */
    RCC->APB1ENR &= ~RCC_APB1ENR_USART2EN;
}

void uart_write_byte(uint8_t data) {
    while (!(USART2->SR & USART_SR_TXE));
    USART2->DR = data;
}

void uart_write(uint8_t* data, const uint32_t length) {
    for (uint32_t i = 0; i < length; i++) {
        uart_write_byte(data[i]);
    }
    while (!(USART2->SR & USART_SR_TC));
}

uint32_t uart_read(uint8_t* data, const uint32_t length) {
    if (length == 0) return 0;

    for (uint32_t bytes_read = 0; bytes_read < length; bytes_read++) {
        if (!ring_buffer_read(&rb, &data[bytes_read])) {
            return bytes_read;
        }
    }
    return length;
}

uint8_t uart_read_byte(void) {
    uint8_t byte = 0;
    (void)uart_read(&byte, 1);
    return byte;
}

bool uart_data_available(void) {
    return !ring_buffer_empty(&rb);
}
