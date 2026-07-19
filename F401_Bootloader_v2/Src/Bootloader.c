/*
 * bootloader.c
 *
 * Main execution file for the bare-metal STM32 bootloader.
 * Handles hardware initialization, UART packet state machine,
 * flash memory writing, integrity validation, and application handoff.
 */

#include "firmware-info.h"
#include "common-defines.h"
#include "stm32f401xe.h"
#include "system.h"
#include "uart.h"
#include "comms.h"
#include "bl-flash.h"
#include "crc.h"
#include "simple-timer.h"

#include "ext-flash.h"

#define SYNC_SEQ_0 (0xC4)
#define SYNC_SEQ_1 (0x55)
#define SYNC_SEQ_2 (0x7E)
#define SYNC_SEQ_3 (0x10)

#define DEFAULT_TIMEOUT	(5000)

#define EXT_FLASH_SECTOR_SIZE (4096)
#define EXT_FLASH_START_ADDR  (0U)

/**
 * @brief Bootloader state machine stages.
 * @details
 * 1. Sync & Handshake (UART)
 * 2. Download to External SPI Flash
 * 3. Validate External Memory (Hardware CRC32)
 * 4. Erase Internal Application Space
 * 5. Copy External Flash to Internal Flash
 * 6. Boot Application
 */
typedef enum bl_state_t {
    BL_State_Sync,
    BL_State_WaitForUpdateReq,
    BL_State_DeviceIDReq,
    BL_State_DeviceIDRes,
    BL_State_FWLengthReq,
    BL_State_FWLengthRes,
    BL_State_EraseExtMem,
    BL_State_ReceiveFirmware,
    BL_State_ValidateExtMem,
    BL_State_EraseApplication,
    BL_State_WriteApplication,
    BL_State_Done,
} bl_state_t;

static bl_state_t state = BL_State_Sync;
static uint32_t fw_length = 0;
static uint32_t bytes_written = 0;
static uint8_t sync_seq[4] = {0};
static simple_timer_t timer;
static comms_packet_t temp_packet;

/**
 * @brief Triggers a software system reset via the ARM System Control Block.
 */
static void scb_reset_core(void) {
    SCB->AIRCR = (0x05FA0000 | (1 << 2));
    __asm volatile("dsb" ::: "memory");
    while(1);
}

/**
 * @brief Configures PA2 (TX) and PA3 (RX) for Alternate Function UART2.
 */
static void gpio_setup(void){
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    GPIOA->MODER &= ~((0x3 << GPIO_MODER_MODER2_Pos) | (0x3 << GPIO_MODER_MODER3_Pos));
    GPIOA->MODER |= ((0x2 << GPIO_MODER_MODER2_Pos) | (0x2 << GPIO_MODER_MODER3_Pos));
    GPIOA->AFR[0] &= ~((0xF << GPIO_AFRL_AFSEL2_Pos) | (0xF << GPIO_AFRL_AFSEL3_Pos));
    GPIOA->AFR[0] |= ((0x7 << GPIO_AFRL_AFSEL2_Pos) | (0x7 << GPIO_AFRL_AFSEL3_Pos));
}

/**
 * @brief Reverts PA2 and PA3 back to their default analog states and disables clocks.
 */
static void gpio_teardown(void){
    GPIOA->AFR[0] &= ~((0xF << GPIO_AFRL_AFSEL2_Pos) | (0xF << GPIO_AFRL_AFSEL3_Pos));
    GPIOA->MODER &= ~((0x3 << GPIO_MODER_MODER2_Pos) | (0x3 << GPIO_MODER_MODER3_Pos));
    GPIOA->MODER |= ((0x3 << GPIO_MODER_MODER2_Pos) | (0x3 << GPIO_MODER_MODER3_Pos));
    RCC->AHB1ENR &= ~RCC_AHB1ENR_GPIOAEN;
}

/**
 * @brief Relocates the vector table, initializes the MSP, and executes the firmware jump.
 */
void jump_to_main(){
    typedef void (*void_fn) (void);
    uint32_t* main_vector_table = (uint32_t*)(MAIN_APP_START_ADDRESS);

    uint32_t app_stack_pointer = main_vector_table[0];
    void_fn jump_fn = (void_fn)main_vector_table[1];
    SCB->VTOR = MAIN_APP_START_ADDRESS;

    __asm volatile("msr msp, %0" : : "r" (app_stack_pointer));
    jump_fn();
}

/**
 * @brief Verifies the written firmware image using the Hardware CRC engine.
 * @return True if Sentinel, Device ID, and CRC match. False otherwise.
 */
static bool validate_firmware_image(void){
    firmware_info_t* firmware_info = (firmware_info_t*)FWINFO_ADDRESS;
    if((firmware_info->sentinel != FWINFO_SENTINEL) || (firmware_info->device_id != DEVICE_ID)){
        return false;
    }

    const uint32_t* start_address = (const uint32_t*)FWINFO_VALIDATE_FROM;
    uint32_t length_in_bytes = FWINFO_VALIDATE_LENGTH(firmware_info->length);
    uint32_t length_in_words = (length_in_bytes + 3) / 4;

    const uint32_t computed_crc = hw_crc32(start_address, length_in_words);

    return computed_crc == firmware_info->crc32;
}

/**
 * @brief Sends a NACK over UART and aborts the bootloading process.
 */
static void bootloading_fail(void) {
    comms_create_control_packet(&temp_packet, BL_PACKET_NACK_DATA0);
    comms_write(&temp_packet);
    state = BL_State_Done;
}

/**
 * @brief Evaluates the deadman's timer and triggers a failure if elapsed.
 */
static void check_for_timeout(void) {
    if (simple_timer_has_elapsed(&timer)) {
        bootloading_fail();
    }
}

/**
 * @brief Validates the structural integrity of a Device ID response packet.
 */
static bool is_device_id_packet(const comms_packet_t* packet){
    if (packet->length != 2) return false;
    if (packet->data[0] != BL_PACKET_DEVICE_ID_RES_DATA0) return false;

    for (uint8_t i = 2; i < PACKET_DATA_LENGTH; i++) {
        if (packet->data[i] != 0xff) return false;
    }
    return true;
}

/**
 * @brief Validates the structural integrity of a Firmware Length response packet.
 */
static bool is_fw_length_packet(const comms_packet_t* packet){
    if (packet->length != 5) return false;
    if (packet->data[0] != BL_PACKET_FW_LENGTH_RES_DATA0) return false;

    for (uint8_t i = 5; i < PACKET_DATA_LENGTH; i++) {
        if (packet->data[i] != 0xff) return false;
    }
    return true;
}

/**
 * @brief Main execution loop. Drives the OTA state machine and hardware handoff.
 */
int main(void){
    system_init();
    gpio_setup();
    uart_setup();
    ext_flash_gpio_init();
    ext_flash_spi_init();
    comms_setup();

    simple_timer_setup(&timer, DEFAULT_TIMEOUT, false);

    while (state != BL_State_Done) {
        if (state == BL_State_Sync) {
            if (uart_data_available()) {
                sync_seq[0] = sync_seq[1];
                sync_seq[1] = sync_seq[2];
                sync_seq[2] = sync_seq[3];
                sync_seq[3] = uart_read_byte();

                bool is_match = sync_seq[0] == SYNC_SEQ_0;
                is_match = is_match && (sync_seq[1] == SYNC_SEQ_1);
                is_match = is_match && (sync_seq[2] == SYNC_SEQ_2);
                is_match = is_match && (sync_seq[3] == SYNC_SEQ_3);

                if (is_match) {
                    comms_create_control_packet(&temp_packet, BL_PACKET_SYNC_OBSERVED_DATA0);
                    comms_write(&temp_packet);
                    simple_timer_reset(&timer);
                    state = BL_State_WaitForUpdateReq;
                } else {
                    check_for_timeout();
                }
            } else {
                check_for_timeout();
            }
            continue;
        }

        comms_update();

        switch (state) {
            case BL_State_WaitForUpdateReq: {
                if (comms_packets_available()) {
                    comms_read(&temp_packet);
                    if (comms_is_control_packet(&temp_packet, BL_PACKET_FW_UPDATE_REQ_DATA0)) {
                        simple_timer_reset(&timer);
                        comms_create_control_packet(&temp_packet, BL_PACKET_FW_UPDATE_RES_DATA0);
                        comms_write(&temp_packet);
                        state = BL_State_DeviceIDReq;
                    } else {
                        bootloading_fail();
                    }
                } else {
                    check_for_timeout();
                }
            } break;

            case BL_State_DeviceIDReq: {
                simple_timer_reset(&timer);
                comms_create_control_packet(&temp_packet, BL_PACKET_DEVICE_ID_REQ_DATA0);
                comms_write(&temp_packet);
                state = BL_State_DeviceIDRes;
            } break;

            case BL_State_DeviceIDRes: {
                if (comms_packets_available()) {
                    comms_read(&temp_packet);
                    if (is_device_id_packet(&temp_packet) && (temp_packet.data[1] == DEVICE_ID)) {
                        simple_timer_reset(&timer);
                        state = BL_State_FWLengthReq;
                    } else {
                        bootloading_fail();
                    }
                } else {
                    check_for_timeout();
                }
            } break;

            case BL_State_FWLengthReq: {
                simple_timer_reset(&timer);
                comms_create_control_packet(&temp_packet, BL_PACKET_FW_LENGTH_REQ_DATA0);
                comms_write(&temp_packet);
                state = BL_State_FWLengthRes;
            } break;

            case BL_State_FWLengthRes: {
                if (comms_packets_available()) {
                    comms_read(&temp_packet);
                    fw_length = (
                        (temp_packet.data[1])       |
                        (temp_packet.data[2] << 8)  |
                        (temp_packet.data[3] << 16) |
                        (temp_packet.data[4] << 24)
                    );

                    if (is_fw_length_packet(&temp_packet) && (fw_length <= MAX_FW_LENGTH)) {
                        state = BL_State_EraseExtMem;
                    } else {
                        bootloading_fail();
                    }
                } else {
                    check_for_timeout();
                }
            } break;

            case BL_State_EraseExtMem: {
                uint32_t noOfSectors = (fw_length + EXT_FLASH_SECTOR_SIZE - 1) / EXT_FLASH_SECTOR_SIZE;
                uint32_t eraseAddr = EXT_FLASH_START_ADDR;
                for(uint32_t i = 0; i < noOfSectors; i++){
                    flash_erase_sector(eraseAddr);
                    eraseAddr += EXT_FLASH_SECTOR_SIZE;
                }
                comms_create_control_packet(&temp_packet, BL_PACKET_READY_FOR_DATA_DATA0);
                comms_write(&temp_packet);
                state = BL_State_ReceiveFirmware;
            } break;

            case BL_State_ReceiveFirmware: {
                if (comms_packets_available()) {
                    comms_read(&temp_packet);
                    const uint8_t packet_length = (temp_packet.length & 0x0f) + 1;
                    flash_page_program(EXT_FLASH_START_ADDR + bytes_written, temp_packet.data, packet_length);
                    bytes_written += packet_length;
                    simple_timer_reset(&timer);

                    if (bytes_written >= fw_length) {
                        state = BL_State_ValidateExtMem;
                    } else {
                        comms_create_control_packet(&temp_packet, BL_PACKET_READY_FOR_DATA_DATA0);
                        comms_write(&temp_packet);
                    }
                } else {
                    check_for_timeout();
                }
            } break;

            /**
             * @brief State: ValidateExtMem
             * Streams firmware from SPI flash into the hardware CRC32 peripheral.
             * Skips the vector table offset. Aborts update if validation fails.
             */
            case BL_State_ValidateExtMem: {
                firmware_info_t local_firmware_info;
                uint32_t struct_offset = EXT_FLASH_START_ADDR + (FWINFO_ADDRESS - MAIN_APP_START_ADDRESS);
                flash_read_data(struct_offset, (uint8_t*)&local_firmware_info, sizeof(firmware_info_t));

                if ((local_firmware_info.sentinel != FWINFO_SENTINEL) || (local_firmware_info.device_id != DEVICE_ID)) {
                    bootloading_fail();
                    break;
                }

                uint32_t chunk_buffer[64];
                uint32_t bytes_hashed = 0;
                uint32_t validate_offset = FWINFO_VALIDATE_FROM - MAIN_APP_START_ADDRESS;
                uint32_t total_bytes_to_hash = FWINFO_VALIDATE_LENGTH(local_firmware_info.length);

                hw_crc_stream_start();

                while (bytes_hashed < total_bytes_to_hash) {
                    uint32_t remaining_bytes = total_bytes_to_hash - bytes_hashed;
                    uint32_t current_chunk_bytes = (remaining_bytes >= 256) ? 256 : remaining_bytes;

                    // Read chunk with offset to bypass vector table and metadata
                    flash_read_data(EXT_FLASH_START_ADDR + validate_offset + bytes_hashed,
                                    (uint8_t*)chunk_buffer,
                                    current_chunk_bytes);

                    uint32_t current_chunk_words = (current_chunk_bytes + 3) / 4;
                    hw_crc_stream_accumulate(chunk_buffer, current_chunk_words);

                    bytes_hashed += current_chunk_bytes;
                }

                uint32_t computed_crc = hw_crc_stream_finalize();

                if (computed_crc == local_firmware_info.crc32) {
                    bytes_written = 0;
                    simple_timer_reset(&timer);
                    state = BL_State_EraseApplication;
                } else {
                    bootloading_fail();
                }
            } break;

            case BL_State_EraseApplication: {
                bl_flash_erase_main_application();
                bytes_written = 0;
                simple_timer_reset(&timer);
                state = BL_State_WriteApplication;
            } break;

            case BL_State_WriteApplication: {
                uint8_t chunk_buffer[256];

                // Execute offline copy phase (SPI Flash -> Internal Flash)
                while (bytes_written < fw_length) {
                    uint32_t remaining = fw_length - bytes_written;
                    uint32_t current_chunk_size = (remaining >= 256) ? 256 : remaining;

                    flash_read_data(EXT_FLASH_START_ADDR + bytes_written, chunk_buffer, current_chunk_size);
                    bl_flash_write(MAIN_APP_START_ADDRESS + bytes_written, chunk_buffer, current_chunk_size);

                    bytes_written += current_chunk_size;
                }

                // Handoff complete; notify host
                comms_create_control_packet(&temp_packet, BL_PACKET_UPDATE_SUCCESSFUL_DATA0);
                comms_write(&temp_packet);
                state = BL_State_Done;
            } break;

            default: {
                state = BL_State_Sync;
            }
        }
    }

    system_delay(150);
    uart_teardown();
    gpio_teardown();
    ext_flash_spi_teardown();
    ext_flash_gpio_teardown();
    system_teardown();

    if (validate_firmware_image()) {
        jump_to_main();
    }
    else {
        scb_reset_core();
    }

    return 0;
}
