/*
 * uart.h
 *
 * Bare-metal USART2 driver for the STM32F401RE.
 * Features an interrupt-driven RX ring buffer for non-blocking reception.
 */

#ifndef INC_UART_H_
#define INC_UART_H_

#include "stm32f401xe.h"
#include "common-defines.h"

/**
 * @brief Initializes USART2 at 115200 baud, 8-N-1, and enables the RX interrupt.
 */
void uart_setup(void);

/**
 * @brief Safely disables interrupts, clears registers, and cuts clock power.
 */
void uart_teardown(void);

/**
 * @brief Blocks and transmits a continuous stream of bytes.
 * @param data   Pointer to the payload.
 * @param length Number of bytes to send.
 */
void uart_write(uint8_t* data, const uint32_t length);

/**
 * @brief Blocks until the transmit register is empty, then sends a single byte.
 * @param data Byte to send.
 */
void uart_write_byte(uint8_t data);

/**
 * @brief Pulls data out of the background RX ring buffer.
 * @param data   Pointer to store extracted data.
 * @param length Maximum number of bytes to retrieve.
 * @return The actual number of bytes successfully extracted.
 */
uint32_t uart_read(uint8_t* data, const uint32_t length);

/**
 * @brief Pulls a single byte from the RX ring buffer.
 * @return The extracted byte (returns 0 if empty).
 */
uint8_t uart_read_byte(void);

/**
 * @brief Checks if unread bytes exist in the RX ring buffer.
 * @return True if data is available, false if empty.
 */
bool uart_data_available(void);

#endif /* INC_UART_H_ */
