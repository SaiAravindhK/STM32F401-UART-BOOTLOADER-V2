/*
 * comms.c
 *
 * Implementation of the UART Data-Link Layer.
 * Features a circular ring buffer and a non-blocking RX state machine
 * with automatic ACK/NACK handling.
 */

#include "comms.h"
#include "uart.h"
#include "crc.h"
#include <string.h>

#define PACKET_BUFFER_LENGTH (8)

/**
 * @brief UART Reception State Machine stages.
 */
typedef enum comms_state_t {
	CommsState_Length,
	CommsState_data,
	CommsState_CRC,
} comms_state_t;

static comms_state_t state = CommsState_Length;
static uint8_t data_byte_count = 0;

/* Packet Caches */
static comms_packet_t temp_packet = {.length = 0, .data = {0}, .crc = 0};
static comms_packet_t retx_packet = {.length = 0, .data = {0}, .crc = 0};
static comms_packet_t ack_packet = {.length = 0, .data = {0}, .crc = 0};
static comms_packet_t last_transmitted_packet = {.length = 0, .data = {0}, .crc = 0};

/* Circular Ring Buffer */
static comms_packet_t packet_buffer[PACKET_BUFFER_LENGTH];
static uint32_t packet_read_index = 0;
static uint32_t packet_write_index = 0;
static uint32_t packet_buffer_mask = PACKET_BUFFER_LENGTH - 1;

bool comms_is_control_packet(const comms_packet_t* packet, uint8_t control_byte){
	if(packet->length != 1 || packet->data[0] != control_byte){
		return false;
	}
	for(uint8_t i = 1; i < PACKET_DATA_LENGTH; i++){
		if(packet->data[i] != 0xff){
			return false;
		}
	}
	return true;
}

void comms_create_control_packet(comms_packet_t* packet, uint8_t byte) {
	memset(packet, 0xff, sizeof(comms_packet_t));
	packet->length = 1;
	packet->data[0] = byte;
	packet->crc = comms_compute_crc(packet);
}

void comms_setup(void){
	/* Pre-compute Retransmit (NACK) packet */
	retx_packet.length = 1;
	retx_packet.data[0] = PACKET_RETX_PAYLOAD;
	for(uint8_t i = 1; i < PACKET_DATA_LENGTH; i++){
		retx_packet.data[i] = 0xff;
	}
	retx_packet.crc = comms_compute_crc(&retx_packet);

	/* Pre-compute Acknowledge (ACK) packet */
	ack_packet.length = 1;
	ack_packet.data[0] = PACKET_ACK_PAYLOAD;
	for(uint8_t i = 1; i < PACKET_DATA_LENGTH; i++){
		ack_packet.data[i] = 0xff;
	}
	ack_packet.crc = comms_compute_crc(&ack_packet);
}

/**
 * @brief Polls the UART hardware and advances the reception state machine.
 * Assembles incoming bytes, verifies CRC, handles automatic ACKs/RETXs,
 * and pushes fully verified packets into the ring buffer.
 */
void comms_update(void){
	while(uart_data_available()){
		switch(state){
			case CommsState_Length:{
				temp_packet.length = uart_read_byte();
				state = CommsState_data;
			}break;

			case CommsState_data:{
				temp_packet.data[data_byte_count++] = uart_read_byte();
				if(data_byte_count >= PACKET_DATA_LENGTH){
					data_byte_count = 0;
					state = CommsState_CRC;
				}
			}break;

			case CommsState_CRC:{
				temp_packet.crc = uart_read_byte();

				/* CRC Validation Failure: Request retransmission */
				if(temp_packet.crc != comms_compute_crc(&temp_packet)){
					comms_write(&retx_packet);
					state = CommsState_Length;
					break;
				}

				/* Host requested a retransmission of our last packet */
				if(comms_is_control_packet(&temp_packet, PACKET_RETX_PAYLOAD)){
					comms_write(&last_transmitted_packet);
					state = CommsState_Length;
					break;
				}

				/* Host acknowledged our last packet; do nothing */
				if(comms_is_control_packet(&temp_packet, PACKET_ACK_PAYLOAD)){
					state = CommsState_Length;
					break;
				}

				/* Calculate next write index using bitwise mask (modulo) */
				uint32_t next_write_index = (packet_write_index + 1) & packet_buffer_mask;

				/* Ring buffer overflow trap. Halt execution if debugging. */
				if(next_write_index == packet_read_index){
					__asm__("BKPT #0");
				}

				/* Push valid packet to buffer and auto-ACK */
				memcpy(&packet_buffer[packet_write_index], &temp_packet, sizeof(comms_packet_t));
				packet_write_index = next_write_index;
				comms_write(&ack_packet);
				state = CommsState_Length;
			}break;

			default:{
				state = CommsState_Length;
			}
		}
	}
}

bool comms_packets_available(void){
	return packet_read_index != packet_write_index;
}

void comms_write(comms_packet_t* packet){
	uart_write((uint8_t*)packet, PACKET_LENGTH);
	memcpy(&last_transmitted_packet, packet, sizeof(comms_packet_t));
}

void comms_read(comms_packet_t* packet){
	memcpy(packet, &packet_buffer[packet_read_index], sizeof(comms_packet_t));
	packet_read_index = (packet_read_index + 1) & packet_buffer_mask;
}

uint8_t comms_compute_crc(comms_packet_t* packet){
	return crc8((uint8_t*)packet, PACKET_LENGTH - PACKET_CRC_BYTES);
}
