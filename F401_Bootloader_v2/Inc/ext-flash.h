/**
 * @file ext-flash.h
 * @brief Bare-metal SPI driver for external flash memory staging.
 * @details Handles GPIO initialization, SPI configuration, and raw read/write/erase
 *          transactions without manufacturer HAL abstractions. Designed for
 *          high-speed APB1 bus communication.
 */

#ifndef EXT_FLASH_H_
#define EXT_FLASH_H_

#include "stm32f401xe.h"
#include "common-defines.h"

// PB12 is Active-Low for the flash chip Chip Select (CS)
#define FLASH_CS_ENABLE()  (GPIOB->BSRR = GPIO_BSRR_BR12)
#define FLASH_CS_DISABLE() (GPIOB->BSRR = GPIO_BSRR_BS12)

/**
 * @brief Initializes the GPIO pins (PB12-PB15) for SPI2 Alternate Function.
 * @note Sets PB12 as a General Purpose Output for manual Chip Select (CS) control.
 */
void ext_flash_gpio_init(void);

/**
 * @brief Configures the SPI2 peripheral for Master mode, 8-bit data, and sets the baud rate.
 */
void ext_flash_spi_init(void);

/**
 * @brief Erases a 4KB sector of the external flash.
 * @param address The 24-bit starting address of the sector to erase.
 * @note This function blocks until the flash chip clears its BUSY status bit.
 */
void flash_erase_sector(uint32_t address);

/**
 * @brief Writes up to 256 bytes to a specific page in the external flash.
 * @param address The 24-bit starting address.
 * @param data Pointer to the byte array to write.
 * @param length Number of bytes to write (Max 256).
 * @warning The sector must be erased prior to calling this function.
 * @warning Does not handle page-boundary wrap-around. Ensure aligned writes.
 */
void flash_page_program(uint32_t address, uint8_t *data, uint16_t length);

/**
 * @brief Reads a sequence of bytes from the external flash.
 * @param address The 24-bit starting address.
 * @param buffer Pointer to the destination array.
 * @param length Number of bytes to read.
 */
void flash_read_data(uint32_t address, uint8_t *buffer, uint16_t length);


/*Hardware Teardown*/
void ext_flash_spi_teardown(void);
void ext_flash_gpio_teardown(void);

#endif /* EXT_FLASH_H_ */
