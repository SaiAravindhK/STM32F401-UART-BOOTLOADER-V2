/**
 * @file ext-flash.c
 * @brief Implementation of the bare-metal SPI external flash driver.
 */

#include "ext-flash.h"
#include <stdbool.h>

#define SPI_HW_TIMEOUT             100000
#define FLASH_TRANSACTION_TIMEOUT  10000000

#define CMD_WRITE_EN               0x06U
#define CMD_READ_STATUS_REG1       0x05U
#define CMD_SECTOR_ERASE           0x20U
#define CMD_PAGE_PROGRAM           0x02U
#define CMD_READ_DATA              0x03U

/**
 * @brief Triggers a software system reset via the ARM System Control Block.
 */
static inline void trigger_system_reset(void) {
    // 1. Data Synchronization Barrier: Ensure all memory operations finish
    __asm volatile ("dsb 0xF":::"memory");

    // 2. Write the magic key (0x5FA) and set the SYSRESETREQ bit in the AIRCR register
    SCB->AIRCR = (uint32_t)((0x5FAUL << SCB_AIRCR_VECTKEY_Pos) | SCB_AIRCR_SYSRESETREQ_Msk);

    // 3. Data Synchronization Barrier: Ensure the write goes through
    __asm volatile ("dsb 0xF":::"memory");

    // 4. Hang here and wait for the hardware to reboot
    while(1) {
        __asm volatile ("nop");
    }
}

void ext_flash_spi_init(void) {
    RCC->APB1ENR |= RCC_APB1ENR_SPI2EN;

    uint32_t tempreg = 0;
    tempreg |= (1U << SPI_CR1_MSTR_Pos);      // Master mode
    tempreg |= (0U << SPI_CR1_BIDIMODE_Pos);  // 2-line unidirectional data mode selected
    tempreg |= (0U << SPI_CR1_CPHA_Pos);      // CPHA = 0
    tempreg |= (0U << SPI_CR1_CPOL_Pos);      // CPOL = 0
    tempreg |= (7U << SPI_CR1_BR_Pos);        // Baud rate control
    tempreg |= (0U << SPI_CR1_DFF_Pos);       // 8-bit data frame format
    tempreg |= (1U << SPI_CR1_SSM_Pos);       // Software slave management enabled
    tempreg |= (1U << SPI_CR1_SSI_Pos);       // Internal slave select
    tempreg |= (1U << SPI_CR1_SPE_Pos);       // SPI Enable

    SPI2->CR1 = tempreg;
}

void ext_flash_gpio_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;

    uint32_t tempreg = 0;

    // Configure PB13 (SCK), PB14 (MISO), PB15 (MOSI) as Alternate Function
    GPIOB->MODER &= ~((3U << GPIO_MODER_MODER13_Pos) | (3U << GPIO_MODER_MODER14_Pos) | (3U << GPIO_MODER_MODER15_Pos));
    tempreg |= (2U << GPIO_MODER_MODER13_Pos);
    tempreg |= (2U << GPIO_MODER_MODER14_Pos);
    tempreg |= (2U << GPIO_MODER_MODER15_Pos);
    GPIOB->MODER |= tempreg;

    // Configure PB13, PB14, PB15 as High Speed
    GPIOB->OSPEEDR &= ~((3U << GPIO_OSPEEDR_OSPEED13_Pos) | (3U << GPIO_OSPEEDR_OSPEED14_Pos) | (3U << GPIO_OSPEEDR_OSPEED15_Pos));
    tempreg = (2U << GPIO_OSPEEDR_OSPEED13_Pos);
    tempreg |= (2U << GPIO_OSPEEDR_OSPEED14_Pos);
    tempreg |= (2U << GPIO_OSPEEDR_OSPEED15_Pos);
    GPIOB->OSPEEDR |= tempreg;

    // Set Alternate Function 5 (AF5) for SPI2 on PB13, PB14, PB15
    GPIOB->AFR[1] &= ~((15U << GPIO_AFRH_AFSEL13_Pos) | (15U << GPIO_AFRH_AFSEL14_Pos) | (15U << GPIO_AFRH_AFSEL15_Pos));
    tempreg = (5U << GPIO_AFRH_AFSEL13_Pos);
    tempreg |= (5U << GPIO_AFRH_AFSEL14_Pos);
    tempreg |= (5U << GPIO_AFRH_AFSEL15_Pos);
    GPIOB->AFR[1] |= tempreg;

    // Configure PB12 as General Purpose Output (Chip Select)
    GPIOB->MODER &= ~(3U << GPIO_MODER_MODER12_Pos);
    GPIOB->MODER |= (1U << GPIO_MODER_MODER12_Pos);

    // CRITICAL: Immediately set PB12 HIGH (Deselect the flash chip)
    GPIOB->BSRR = GPIO_BSRR_BS12;
}

/**
 * @brief Transmits and receives a single byte over SPI2.
 * @param tx_data The byte to transmit.
 * @return The byte received from the MISO line.
 * @note Contains a hardware timeout that triggers a system reset if the bus hangs.
 */
static uint8_t spi_transfer(uint8_t tx_data) {
    uint32_t timeout = SPI_HW_TIMEOUT;

    // Wait until Transmit Buffer is Empty (TXE)
    while (!(SPI2->SR & SPI_SR_TXE)) {
        if (--timeout == 0) {
            trigger_system_reset();
        }
    }

    SPI2->DR = tx_data;
    timeout = SPI_HW_TIMEOUT;

    // Wait until Receive Buffer is Not Empty (RXNE)
    while (!(SPI2->SR & SPI_SR_RXNE)) {
        if (--timeout == 0) {
            trigger_system_reset();
        }
    }

    return (uint8_t)SPI2->DR;
}

/**
 * @brief Sends the Write Enable (0x06) command to the flash chip.
 * @note Must be called immediately before any Erase or Program operation.
 */
static void flash_write_enable(void) {
    FLASH_CS_ENABLE();
    spi_transfer(CMD_WRITE_EN);
    FLASH_CS_DISABLE();
}

/**
 * @brief Polls the Status Register 1 (0x05) until the BUSY bit clears.
 * @note Contains a software timeout to prevent infinite hanging if the chip dies.
 */
static void flash_wait_until_ready(void) {
    uint32_t timeout = FLASH_TRANSACTION_TIMEOUT;

    FLASH_CS_ENABLE();
    spi_transfer(CMD_READ_STATUS_REG1);

    while (true) {
        uint8_t val = spi_transfer(0xFFU);

        // If the BUSY bit is 0, the operation is complete.
        if (!(val & 0x01U)) {
            FLASH_CS_DISABLE();
            break;
        }

        if (--timeout == 0) {
            FLASH_CS_DISABLE();
            trigger_system_reset();
        }
    }
}

void flash_erase_sector(uint32_t address) {
    flash_write_enable();

    FLASH_CS_ENABLE();
    spi_transfer(CMD_SECTOR_ERASE);
    spi_transfer((address >> 16) & 0xFF);
    spi_transfer((address >> 8) & 0xFF);
    spi_transfer(address & 0xFF);
    FLASH_CS_DISABLE();

    flash_wait_until_ready();
}

void flash_page_program(uint32_t address, uint8_t *data, uint16_t length) {
    flash_write_enable();

    FLASH_CS_ENABLE();
    spi_transfer(CMD_PAGE_PROGRAM);
    spi_transfer((address >> 16) & 0xFF);
    spi_transfer((address >> 8) & 0xFF);
    spi_transfer(address & 0xFF);

    for (uint32_t i = 0; i < length; i++) {
        spi_transfer(data[i]);
    }

    FLASH_CS_DISABLE();
    flash_wait_until_ready();
}

void flash_read_data(uint32_t address, uint8_t *buffer, uint16_t length) {
    FLASH_CS_ENABLE();

    spi_transfer(CMD_READ_DATA);
    spi_transfer((address >> 16) & 0xFF);
    spi_transfer((address >> 8) & 0xFF);
    spi_transfer(address & 0xFF);

    for (uint32_t i = 0; i < length; i++) {
        buffer[i] = spi_transfer(0xFFU);
    }

    FLASH_CS_DISABLE();
}

void ext_flash_spi_teardown(void) {
    // 1. Disable the SPI2 peripheral
    SPI2->CR1 &= ~SPI_CR1_SPE_Msk;

    // 2. Clear all configuration bits in CR1
    SPI2->CR1 = 0x00000000;

    // 3. Disable the SPI2 clock on the APB1 bus
    RCC->APB1ENR &= ~RCC_APB1ENR_SPI2EN;
}

void ext_flash_gpio_teardown(void) {
    // 1. Revert PB12, PB13, PB14, PB15 MODER back to reset state (Input - 00)
    GPIOB->MODER &= ~((3U << GPIO_MODER_MODER12_Pos) | (3U << GPIO_MODER_MODER13_Pos) |
                      (3U << GPIO_MODER_MODER14_Pos) | (3U << GPIO_MODER_MODER15_Pos));

    // 2. Revert OSPEEDR back to reset state (Low speed - 00)
    GPIOB->OSPEEDR &= ~((3U << GPIO_OSPEEDR_OSPEED13_Pos) | (3U << GPIO_OSPEEDR_OSPEED14_Pos) |
                        (3U << GPIO_OSPEEDR_OSPEED15_Pos));

    // 3. Clear Alternate Functions (AFR[1] handles pins 8-15)
    GPIOB->AFR[1] &= ~((15U << GPIO_AFRH_AFSEL13_Pos) | (15U << GPIO_AFRH_AFSEL14_Pos) |
                       (15U << GPIO_AFRH_AFSEL15_Pos));

    // 4. Disable the GPIOB clock on the AHB1 bus
    RCC->AHB1ENR &= ~RCC_AHB1ENR_GPIOBEN;
}
