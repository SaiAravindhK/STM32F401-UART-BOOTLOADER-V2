/**
 * @file crc.c
 * @brief Implementation of CRC integrity checks.
 */

#include "crc.h"
#include "stm32f401xe.h"

uint8_t crc8(uint8_t* data, uint32_t length) {
    uint8_t crc = 0;

    for (uint32_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ 0x07;
            } else {
                crc <<= 1;
            }
        }
    }

    return crc;
}

uint32_t crc32(const uint8_t* data, const uint32_t length) {
    uint8_t byte;
    uint32_t crc = 0xffffffff;
    uint32_t mask;

    for (uint32_t i = 0; i < length; i++) {
        byte = data[i];
        crc = crc ^ byte;

        for (uint8_t j = 0; j < 8; j++) {
            mask = -(crc & 1);
            crc = (crc >> 1) ^ (0xedb88320 & mask);
        }
    }

    return ~crc;
}

uint32_t hw_crc32(const uint32_t *data, uint32_t length_in_words) {
    RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;
    CRC->CR = CRC_CR_RESET;

    for (uint32_t i = 0; i < length_in_words; i++) {
        CRC->DR = data[i];
    }

    uint32_t final_crc = CRC->DR;
    RCC->AHB1ENR &= ~RCC_AHB1ENR_CRCEN;

    return final_crc;
}

void hw_crc_stream_start(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_CRCEN;
    CRC->CR = CRC_CR_RESET;
}

void hw_crc_stream_accumulate(const uint32_t *data, uint32_t length_in_words) {
    for (uint32_t i = 0; i < length_in_words; i++) {
        CRC->DR = data[i];
    }
}

uint32_t hw_crc_stream_finalize(void) {
    uint32_t final_crc = CRC->DR;
    RCC->AHB1ENR &= ~RCC_AHB1ENR_CRCEN;
    return final_crc;
}
