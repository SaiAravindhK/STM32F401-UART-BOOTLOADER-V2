/*
 * bl-flash.c
 *
 * Implementation of the bare-metal flash memory driver.
 */

#include "bl-flash.h"

/* STM32F4 Flash Unlock Keys */
#define KEY1 0x45670123U
#define KEY2 0xCDEF89ABU

/* Target flash sectors for the main application (0x08008000 to 0x0807FFFF) */
#define MAIN_APP_SECTOR_START 2
#define MAIN_APP_SECTOR_END   7

/**
 * @brief Unlocks the flash control register to allow erase/write operations.
 */
static void flash_unlock(void){
	if(FLASH->CR & FLASH_CR_LOCK){
		FLASH->KEYR = KEY1;
		FLASH->KEYR = KEY2;
	}
}

/**
 * @brief Locks the flash control register to prevent accidental modification.
 */
static void flash_lock(void){
	FLASH->CR |= FLASH_CR_LOCK;
}

/**
 * @brief Erases sectors 2 through 7.
 * Configures the peripheral for 32-bit parallelism during the erase.
 */
void bl_flash_erase_main_application(void){
	flash_unlock();

	for(uint32_t current_sector = MAIN_APP_SECTOR_START; current_sector <= MAIN_APP_SECTOR_END; current_sector++){
		while((FLASH->SR & FLASH_SR_BSY));

		FLASH->CR &= ~(FLASH_CR_SNB_Msk | FLASH_CR_PSIZE_Msk);

		FLASH->CR |= (FLASH_CR_SER);
		FLASH->CR |= (0x2U << FLASH_CR_PSIZE_Pos);

		FLASH->CR |= (current_sector << FLASH_CR_SNB_Pos);
		FLASH->CR |= (FLASH_CR_STRT);

		while((FLASH->SR & FLASH_SR_BSY));
	}
	FLASH->CR &= ~FLASH_CR_SER;

	flash_lock();
}

/**
 * @brief Writes data to flash memory byte-by-byte.
 * Clears PSIZE to default to 8-bit programming.
 * * @param address The starting flash memory address.
 * @param data    Pointer to the payload buffer.
 * @param length  Total bytes to write.
 */
void bl_flash_write(uint32_t address, const uint8_t* data, const uint32_t length){
	flash_unlock();

	while((FLASH->SR & FLASH_SR_BSY));

	FLASH->CR &= ~(FLASH_CR_PSIZE_Msk);
	FLASH->CR |= (FLASH_CR_PG);

	for(uint32_t i = 0; i < length; i++){
		*(volatile uint8_t*)(address + i) = data[i];
		while((FLASH->SR & FLASH_SR_BSY));
	}

	while((FLASH->SR & FLASH_SR_BSY));
	FLASH->CR &= ~(FLASH_CR_PG);

	flash_lock();
}
