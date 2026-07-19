/**
 * @file crc.h
 * @brief Integrity hashing functions for the OTA bootloader.
 * @details Provides software-based CRC8/CRC32 and hardware-accelerated CRC32.
 *          The hardware implementation utilizes the STM32F4 silicon CRC engine.
 */

#ifndef INC_CRC_H_
#define INC_CRC_H_

#include <stdint.h>

/**
 * @brief Calculates an 8-bit CRC for UART packet validation.
 * @details Uses polynomial 0x07.
 * @param data Pointer to the byte buffer.
 * @param length Number of bytes to process.
 * @return Computed 8-bit CRC.
 */
uint8_t crc8(uint8_t* data, uint32_t length);

/**
 * @brief Legacy software CRC32 calculation.
 * @details Standard Ethernet implementation (Reflected, Polynomial 0xEDB88320).
 * @param data Pointer to the byte buffer.
 * @param length Number of bytes to process.
 * @return Computed 32-bit CRC.
 */
uint32_t crc32(const uint8_t* data, const uint32_t length);

/**
 * @brief Hardware-accelerated CRC32 using the STM32F4 silicon engine.
 * @details Matches raw silicon output (Non-reflected, Polynomial 0x04C11DB7).
 *          Self-contained function that initializes, calculates, and de-initializes.
 * @param data Pointer to a 32-bit word array.
 * @param length_in_words Number of 32-bit words to process.
 * @return Raw computed 32-bit CRC.
 */
uint32_t hw_crc32(const uint32_t *data, uint32_t length_in_words);

/**
 * @brief Initializes the hardware CRC peripheral for streaming data.
 * @note Enables the AHB1 clock for the CRC engine and resets the data register.
 */
void hw_crc_stream_start(void);

/**
 * @brief Feeds a chunk of data into the active hardware CRC engine.
 * @param data Pointer to a 32-bit word array.
 * @param length_in_words Number of 32-bit words in this chunk.
 * @warning hw_crc_stream_start() must be called prior to this function.
 */
void hw_crc_stream_accumulate(const uint32_t *data, uint32_t length_in_words);

/**
 * @brief Finalizes the hardware CRC calculation and returns the hash.
 * @note Disables the CRC peripheral clock to conserve power.
 * @return The final accumulated 32-bit CRC value.
 */
uint32_t hw_crc_stream_finalize(void);

#endif /* INC_CRC_H_ */
