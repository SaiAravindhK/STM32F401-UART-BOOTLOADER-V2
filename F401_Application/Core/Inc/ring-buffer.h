/*
 * ring-buffer.h
 *
 * Fast, modulo-free circular ring buffer implementation.
 * Designed for ISR-safe byte buffering in bare-metal environments.
 */

#ifndef INC_RING_BUFFER_H_
#define INC_RING_BUFFER_H_

#include "common-defines.h"

/**
 * @brief Ring buffer instance structure.
 */
typedef struct ring_buffer_t {
  uint8_t* buffer;
  uint32_t mask;
  uint32_t read_index;
  uint32_t write_index;
} ring_buffer_t;

/**
 * @brief Initializes a ring buffer instance.
 * @warning The size parameter MUST be a perfect power of two (e.g., 8, 16, 32, 128)
 * for the bitwise mask wrap-around to function correctly.
 * @param rb     Pointer to the ring buffer instance.
 * @param buffer Pointer to the statically allocated byte array.
 * @param size   Total size of the byte array.
 */
void ring_buffer_setup(ring_buffer_t* rb, uint8_t* buffer, uint32_t size);

/**
 * @brief Checks if the buffer is empty.
 * @param rb Pointer to the ring buffer instance.
 * @return True if empty, false if data is available.
 */
bool ring_buffer_empty(ring_buffer_t* rb);

/**
 * @brief Writes a single byte into the ring buffer.
 * @param rb   Pointer to the ring buffer instance.
 * @param byte The byte to write.
 * @return True if successful, false if the buffer is full (overflow).
 */
bool ring_buffer_write(ring_buffer_t* rb, uint8_t byte);

/**
 * @brief Reads a single byte from the ring buffer.
 * @param rb   Pointer to the ring buffer instance.
 * @param byte Pointer to a variable where the extracted byte will be stored.
 * @return True if a byte was read, false if the buffer was empty.
 */
bool ring_buffer_read(ring_buffer_t* rb, uint8_t* byte);

#endif /* INC_RING_BUFFER_H_ */
