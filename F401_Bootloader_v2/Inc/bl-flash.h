/*
 * bl-flash.h
 *
 * Bare-metal flash memory driver for STM32F401RE bootloader.
 * Handles erasing and writing to the internal flash sectors.
 */

#ifndef BL_FLASH_H_
#define BL_FLASH_H_

#include "common-defines.h"
#include "stm32f401xe.h"

/**
 * @brief Erases the internal flash sectors dedicated to the main application.
 * Specifically targets Sectors 2 through 7(Sector 0 and Sector 1 belongs to the bootloader.
 */
void bl_flash_erase_main_application(void);

/**
 * @brief Writes a buffer of bytes directly to internal flash memory.
 * * @param address The starting flash memory address to write to.
 * @param data    Pointer to the byte array payload.
 * @param length  Number of bytes to write.
 */
void bl_flash_write(const uint32_t address, const uint8_t* data, const uint32_t length);

#endif /* BL_FLASH_H_ */
