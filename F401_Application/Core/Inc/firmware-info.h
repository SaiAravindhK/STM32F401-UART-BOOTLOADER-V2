/*
 * firmware-info.h
 *
 * Shared architectural contract for the OTA bootloader system.
 * Defines the flash memory map, vector table offsets, and the structural
 * layout of the firmware metadata crater.
 */

#ifndef INC_FIRMWARE_INFO_H_
#define INC_FIRMWARE_INFO_H_

#include "stm32f401xe.h"
#include "common-defines.h"

/* --- Hardware & Memory Map Definitions --- */

/* STM32F401RE Vector Table Size (101 exceptions/interrupts * 4 bytes each) */
#define VECTOR_TABLE_ENTRIES (101U)
#define VECTOR_TABLE_SIZE    (VECTOR_TABLE_ENTRIES * sizeof(uint32_t))

/* * Flash Layout: Bootloader occupies Sector 0 & 1 (32KB total).
 * Main Application starts at Sector 2.
 * Total internal flash is 512KB.
 */
#define BOOTLOADER_SIZE        (0x8000U)
#define MAIN_APP_START_ADDRESS (FLASH_BASE + BOOTLOADER_SIZE)
#define MAX_FW_LENGTH          ((1024 * 512) - BOOTLOADER_SIZE)

/* Hardware identifier to prevent flashing incorrect firmware */
#define DEVICE_ID              (0x42)


/* --- Firmware Metadata (The Information Crater) --- */

/* Magic word placed at the start of the struct to prove it exists */
#define FWINFO_SENTINEL        (0xDEADC0DE)

/* The metadata struct sits immediately after the 404-byte Vector Table */
#define FWINFO_ADDRESS         (MAIN_APP_START_ADDRESS + VECTOR_TABLE_SIZE)

/* * CRC Calculation Bounds:
 * The CRC engine hashes the firmware starting immediately *after* the metadata struct,
 * all the way to the end of the compiled binary.
 */
#define FWINFO_VALIDATE_FROM             (FWINFO_ADDRESS + sizeof(firmware_info_t))
#define FWINFO_VALIDATE_LENGTH(fw_length) (fw_length - (VECTOR_TABLE_SIZE + sizeof(firmware_info_t)))

/**
 * @brief Firmware Metadata Header.
 * * Embedded directly into the main application binary by the linker script.
 * Must remain exactly 40 bytes (10 words) to maintain memory alignment.
 */
typedef struct firmware_info_t {
  uint32_t sentinel;  /* 0xDEADC0DE */
  uint32_t device_id; /* Hardware compatibility check */
  uint32_t version;   /* Semantic versioning */
  uint32_t length;    /* Total size of the `.bin` file in bytes */
  uint32_t reserved0; /* Padding for future-proofing */
  uint32_t reserved1;
  uint32_t reserved2;
  uint32_t reserved3;
  uint32_t reserved4;
  uint32_t crc32;     /* Hardware CRC32 signature of the application code */
} firmware_info_t;

#endif /* INC_FIRMWARE_INFO_H_ */
