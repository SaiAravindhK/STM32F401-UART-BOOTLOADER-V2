/*
 * comms.h
 *
 * Custom Data-Link Layer over UART for the OTA bootloader.
 * Handles packet structure, protocol commands, and error checking.
 */

#ifndef COMMS_H_
#define COMMS_H_

#include "common-defines.h"

/* Packet Architecture */
#define PACKET_DATA_LENGTH  (16)
#define PACKET_LENGTH_BYTES (1)
#define PACKET_CRC_BYTES 	(1)
#define PACKET_LENGTH 		(PACKET_LENGTH_BYTES + PACKET_DATA_LENGTH + PACKET_CRC_BYTES)

/* Automatic Control Payloads */
#define PACKET_RETX_PAYLOAD (0X19)
#define PACKET_ACK_PAYLOAD  (0X15)

/* Bootloader Protocol Commands */
#define BL_PACKET_SYNC_OBSERVED_DATA0     (0x20)
#define BL_PACKET_FW_UPDATE_REQ_DATA0     (0x31)
#define BL_PACKET_FW_UPDATE_RES_DATA0     (0x37)
#define BL_PACKET_DEVICE_ID_REQ_DATA0     (0x3C)
#define BL_PACKET_DEVICE_ID_RES_DATA0     (0x3F)
#define BL_PACKET_FW_LENGTH_REQ_DATA0     (0x42)
#define BL_PACKET_FW_LENGTH_RES_DATA0     (0x45)
#define BL_PACKET_READY_FOR_DATA_DATA0    (0x48)
#define BL_PACKET_UPDATE_SUCCESSFUL_DATA0 (0x54)
#define BL_PACKET_NACK_DATA0              (0x59)

/**
 * @brief Standardized communication packet structure.
 */
typedef struct comms_packet_t {
	uint8_t length;
	uint8_t data[PACKET_DATA_LENGTH];
	uint8_t crc;
} comms_packet_t;

/**
 * @brief Initializes the communications layer and pre-computes control packets.
 */
void comms_setup(void);

/**
 * @brief Main RX state machine. Must be called repeatedly in the main loop.
 */
void comms_update(void);

/**
 * @brief Checks if a verified packet is waiting in the ring buffer.
 * @return True if packets are available, false if the buffer is empty.
 */
bool comms_packets_available(void);

/**
 * @brief Generates a standard control packet with a specific byte payload.
 * @param packet Pointer to the packet to format.
 * @param byte   The control byte to insert into data[0].
 */
void comms_create_control_packet(comms_packet_t* packet, uint8_t byte);

/**
 * @brief Validates if a packet matches a specific control command.
 * @param packet       Pointer to the packet to evaluate.
 * @param control_byte The expected command byte.
 * @return True if it matches and the rest of the payload is padded with 0xFF.
 */
bool comms_is_control_packet(const comms_packet_t* packet, uint8_t control_byte);

/**
 * @brief Transmits a packet over UART and caches it for potential retransmission.
 * @param packet Pointer to the packet to transmit.
 */
void comms_write(comms_packet_t* packet);

/**
 * @brief Extracts the oldest valid packet from the ring buffer.
 * @param packet Pointer to where the extracted packet should be copied.
 */
void comms_read(comms_packet_t* packet);

/**
 * @brief Calculates the CRC8 hash of a packet (excluding the CRC byte itself).
 * @param packet Pointer to the packet.
 * @return The computed 8-bit CRC.
 */
uint8_t comms_compute_crc(comms_packet_t* packet);

#endif /* COMMS_H_ */
