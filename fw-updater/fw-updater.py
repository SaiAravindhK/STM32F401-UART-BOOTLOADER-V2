"""
fw-updater.py

Host-side Python tool for the bare-metal STM32 OTA Bootloader.
Handles binary parsing, metadata injection (CRC32, size, version),
and packetized UART transmission using a custom ACK/NACK protocol.
"""

import sys
import time
import struct
import threading
import serial

# --- Data-Link Protocol Constants ---
PACKET_LENGTH_BYTES   = 1
PACKET_DATA_BYTES     = 16
PACKET_CRC_BYTES      = 1
PACKET_CRC_INDEX      = PACKET_LENGTH_BYTES + PACKET_DATA_BYTES
PACKET_LENGTH         = PACKET_LENGTH_BYTES + PACKET_DATA_BYTES + PACKET_CRC_BYTES

PACKET_ACK_DATA0      = 0x15
PACKET_RETX_DATA0     = 0x19

# --- Bootloader Command Payloads ---
BL_PACKET_SYNC_OBSERVED_DATA0     = 0x20
BL_PACKET_FW_UPDATE_REQ_DATA0     = 0x31
BL_PACKET_FW_UPDATE_RES_DATA0     = 0x37
BL_PACKET_DEVICE_ID_REQ_DATA0     = 0x3C
BL_PACKET_DEVICE_ID_RES_DATA0     = 0x3F
BL_PACKET_FW_LENGTH_REQ_DATA0     = 0x42
BL_PACKET_FW_LENGTH_RES_DATA0     = 0x45
BL_PACKET_READY_FOR_DATA_DATA0    = 0x48
BL_PACKET_UPDATE_SUCCESSFUL_DATA0 = 0x54
BL_PACKET_NACK_DATA0              = 0x59

# --- Flash Memory Map Configuration ---
BOOTLOADER_SIZE       = 0x8000
VECTOR_TABLE_SIZE     = 0x0194  # 404 bytes (101 vectors * 4 bytes)
FIRMWARE_INFO_SIZE    = 10 * 4

FWINFO_VALIDATE_FROM    = VECTOR_TABLE_SIZE + FIRMWARE_INFO_SIZE
FWINFO_DEVICE_ID_OFFSET = VECTOR_TABLE_SIZE + (1 * 4)
FWINFO_VERSION_OFFSET   = VECTOR_TABLE_SIZE + (2 * 4)
FWINFO_LENGTH_OFFSET    = VECTOR_TABLE_SIZE + (3 * 4)
FWINFO_CRC32_OFFSET     = VECTOR_TABLE_SIZE + (9 * 4)

SYNC_SEQ = bytes([0xC4, 0x55, 0x7E, 0x10])
DEFAULT_TIMEOUT = 5.0

# --- Serial Configuration ---
SERIAL_PATH = "COM3" 
BAUD_RATE = 115200


def crc8(data: bytes) -> int:
    """
    Computes an 8-bit CRC using polynomial 0x07.
    Provides data-link layer integrity for UART packets.
    
    Args:
        data (bytes): The raw byte sequence to hash.
        
    Returns:
        int: The computed 8-bit CRC value.
    """
    crc = 0
    for byte in data:
        crc = (crc ^ byte) & 0xFF
        for _ in range(8):
            if crc & 0x80:
                crc = ((crc << 1) ^ 0x07) & 0xFF
            else:
                crc = (crc << 1) & 0xFF
    return crc


def crc32(data: bytes, length: int) -> int:
    """
    Mimics the STM32F4 Hardware CRC32 engine.
    Polynomial: 0x04C11DB7, Initial: 0xFFFFFFFF
    Pads data to 32-bit boundaries before computation to match the STM32 hardware behavior.
    
    Args:
        data (bytes): The firmware binary payload.
        length (int): The exact length of the payload in bytes.
        
    Returns:
        int: The computed 32-bit CRC value formatted for the STM32 hardware engine.
    """
    crc = 0xFFFFFFFF
    
    padded_data = bytearray(data[:length])
    while len(padded_data) % 4 != 0:
        padded_data.append(0xFF)
        
    for i in range(0, len(padded_data), 4):
        word = struct.unpack('<I', padded_data[i:i+4])[0]
        
        crc = (crc ^ word) & 0xFFFFFFFF
        for _ in range(32):
            if crc & 0x80000000:
                crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF
            else:
                crc = (crc << 1) & 0xFFFFFFFF
                
    return crc & 0xFFFFFFFF


class Logger:
    """Standardized console output formatting for the OTA process."""
    
    @staticmethod
    def info(message: str): 
        print(f"[.] {message}")
        
    @staticmethod
    def success(message: str): 
        print(f"[$] {message}")
        
    @staticmethod
    def error(message: str): 
        print(f"[!] {message}")


class Packet:
    """
    Represents a standard OTA transmission packet.
    Handles internal byte padding, length mapping, and automatic CRC generation.
    """
    def __init__(self, length: int, data: bytes, crc: int = None):
        self.length = length
        self.data = bytearray(data)
        
        # Pad data to maintain fixed packet length
        bytes_to_pad = PACKET_DATA_BYTES - len(self.data)
        if bytes_to_pad > 0:
            self.data.extend(b'\xFF' * bytes_to_pad)
            
        self.crc = self.compute_crc() if crc is None else crc

    def compute_crc(self) -> int:
        """Calculates the CRC8 of the packet length and payload."""
        all_data = bytes([self.length]) + self.data
        return crc8(all_data)

    def to_buffer(self) -> bytes:
        """Serializes the packet for UART transmission."""
        return bytes([self.length]) + self.data + bytes([self.crc])

    def is_single_byte_packet(self, byte: int) -> bool:
        """Evaluates if the packet is a specific 1-byte command payload."""
        if self.length != 1 or self.data[0] != byte: 
            return False
        for i in range(1, PACKET_DATA_BYTES):
            if self.data[i] != 0xFF: 
                return False
        return True

    def is_ack(self) -> bool:
        return self.is_single_byte_packet(PACKET_ACK_DATA0)

    def is_retx(self) -> bool:
        return self.is_single_byte_packet(PACKET_RETX_DATA0)

    @classmethod
    def create_single_byte_packet(cls, byte: int):
        """Factory method to construct a single-byte command packet."""
        return cls(1, bytes([byte]))

# Pre-computed control packets
Packet.retx = Packet.create_single_byte_packet(PACKET_RETX_DATA0)
Packet.ack = Packet.create_single_byte_packet(PACKET_ACK_DATA0)

# --- Global State ---
uart = serial.Serial(SERIAL_PATH, BAUD_RATE, timeout=0.1)
packets = []
rx_buffer = bytearray()
last_packet = Packet.create_single_byte_packet(0xFF)


def write_packet(packet: Packet):
    """
    Transmits a packet over UART and caches it.
    The cache allows for immediate retransmission if the STM32 requests a RETX.
    """
    global last_packet
    uart.write(packet.to_buffer())
    last_packet = packet


def serial_rx_thread():
    """
    Background daemon thread evaluating the UART RX stream.
    Validates packet integrity via CRC, handles automatic ACK/NACK responses, 
    and deposits validated data packets into the global packet queue.
    """
    global rx_buffer, packets
    while True:
        try:
            if uart.in_waiting:
                data = uart.read(uart.in_waiting)
                rx_buffer.extend(data)

                while len(rx_buffer) >= PACKET_LENGTH:
                    raw = rx_buffer[:PACKET_LENGTH]
                    del rx_buffer[:PACKET_LENGTH] 
                    
                    packet = Packet(raw[0], raw[1:1+PACKET_DATA_BYTES], raw[PACKET_CRC_INDEX])
                    computed_crc = packet.compute_crc()

                    # Data-link layer failure: request retransmission
                    if packet.crc != computed_crc:
                        write_packet(Packet.retx)
                        continue

                    # Peer requested retransmission: send last packet
                    if packet.is_retx():
                        write_packet(last_packet)
                        continue

                    # Standard acknowledgment: ignore and continue
                    if packet.is_ack():
                        continue

                    # Fatal bootloader failure: abort script
                    if packet.is_single_byte_packet(BL_PACKET_NACK_DATA0):
                        Logger.error('Received NACK. Exiting...')
                        sys.exit(1)

                    # Valid data packet received: queue it and ACK the STM32
                    packets.append(packet)
                    write_packet(Packet.ack)
        except Exception:
            break


# Start the background RX thread
rx_thread = threading.Thread(target=serial_rx_thread, daemon=True)
rx_thread.start()


def wait_for_packet(timeout_sec: float = DEFAULT_TIMEOUT) -> Packet:
    """
    Blocks script execution until a valid packet is deposited by the RX thread.
    
    Args:
        timeout_sec (float): Maximum time to wait in seconds before raising an exception.
        
    Returns:
        Packet: The next available packet in the queue.
    """
    start_time = time.time()
    while len(packets) < 1:
        time.sleep(0.001)
        if (time.time() - start_time) >= timeout_sec:
            raise Exception('Timed out waiting for packet')
    return packets.pop(0)


def wait_for_single_byte_packet(byte: int, timeout_sec: float = DEFAULT_TIMEOUT):
    """
    Blocks execution until a specific single-byte command is received.
    If the received packet does not match the expected command, the script exits.
    """
    try:
        packet = wait_for_packet(timeout_sec)
        if packet.length != 1 or packet.data[0] != byte:
            formatted_packet = ' '.join(f"{x:02X}" for x in packet.to_buffer())
            raise Exception(f"Unexpected packet received. Expected single byte 0x{byte:02X}, got {formatted_packet}")
    except Exception as e:
        Logger.error(str(e))
        sys.exit(1)


def sync_with_bootloader(sync_delay: float = 0.5, timeout_sec: float = DEFAULT_TIMEOUT):
    """
    Broadcasts the magic sync sequence until the STM32 bootloader acknowledges.
    Establishes the initial connection for the OTA state machine.
    """
    start_time = time.time()
    while True:
        uart.write(SYNC_SEQ)
        time.sleep(sync_delay)
        
        if len(packets) > 0:
            packet = packets.pop(0)
            if packet.is_single_byte_packet(BL_PACKET_SYNC_OBSERVED_DATA0):
                return
            Logger.error('Wrong packet observed during sync sequence')
            sys.exit(1)
            
        if (time.time() - start_time) >= timeout_sec:
            Logger.error('Timed out waiting for sync sequence observed')
            sys.exit(1)


def main():
    """
    Main OTA orchestration script.
    Loads the binary, dynamically calculates and injects firmware metadata (Length, Version, CRC32),
    negotiates the handshake with the STM32, and streams the payload over the air.
    """
    try:
        Logger.info('Reading the firmware image...')
        
        # NOTE: Assumes firmware.bin contains strictly the application starting at 0x08008000.
        with open('F401_Application.bin', 'rb') as f:
            raw_bin = f.read()
            
        fw_image = bytearray(raw_bin)
        fw_length = len(fw_image)
        Logger.success(f'Read firmware image ({fw_length} bytes)')

        Logger.success('Injecting into firmware information section')
        struct.pack_into('<I', fw_image, FWINFO_LENGTH_OFFSET, fw_length)
        struct.pack_into('<I', fw_image, FWINFO_VERSION_OFFSET, 0x00000001)

        # CRC is calculated ONLY on the application payload, bypassing the vector table and metadata struct
        crc_payload = fw_image[FWINFO_VALIDATE_FROM:]
        crc_value = crc32(crc_payload, fw_length - (VECTOR_TABLE_SIZE + FIRMWARE_INFO_SIZE))
        Logger.info(f'Computed CRC value: 0x{crc_value:08X}')
        struct.pack_into('<I', fw_image, FWINFO_CRC32_OFFSET, crc_value)

        Logger.info('Attempting to sync with the bootloader')
        sync_with_bootloader()
        Logger.success('Synced!')

        Logger.info('Requesting firmware update')
        write_packet(Packet.create_single_byte_packet(BL_PACKET_FW_UPDATE_REQ_DATA0))
        wait_for_single_byte_packet(BL_PACKET_FW_UPDATE_RES_DATA0)
        Logger.success('Firmware update request accepted')

        Logger.info('Waiting for device ID request')
        wait_for_single_byte_packet(BL_PACKET_DEVICE_ID_REQ_DATA0)
        Logger.success('Device ID request received')

        device_id = fw_image[FWINFO_DEVICE_ID_OFFSET]
        device_id_packet = Packet(2, bytes([BL_PACKET_DEVICE_ID_RES_DATA0, device_id]))
        write_packet(device_id_packet)
        Logger.info(f'Responding with device ID 0x{device_id:02X}')

        Logger.info('Waiting for firmware length request')
        wait_for_single_byte_packet(BL_PACKET_FW_LENGTH_REQ_DATA0)
        Logger.success('Firmware length request received')

        fw_length_data = bytearray(5)
        fw_length_data[0] = BL_PACKET_FW_LENGTH_RES_DATA0
        struct.pack_into('<I', fw_length_data, 1, fw_length)
        write_packet(Packet(5, bytes(fw_length_data)))
        Logger.info('Responding with firmware length')

        Logger.info('Waiting for external SPI flash to be erased (this may take a few seconds)...')
        
        bytes_written = 0
        while bytes_written < fw_length:
            # The FIRST chunk must wait for the SPI erase loop to finish.
            # Subsequent chunks use the normal 5-second timeout.
            current_timeout = 15.0 if bytes_written == 0 else DEFAULT_TIMEOUT
            wait_for_single_byte_packet(BL_PACKET_READY_FOR_DATA_DATA0, timeout_sec=current_timeout)

            data_chunk = fw_image[bytes_written : bytes_written + PACKET_DATA_BYTES]
            chunk_length = len(data_chunk)
            
            write_packet(Packet(chunk_length - 1, data_chunk))
            bytes_written += chunk_length

            Logger.info(f'Wrote {chunk_length} bytes ({bytes_written}/{fw_length})')

        Logger.info('Payload transmitted.')
        Logger.info('STM32 is now validating CRC, erasing internal memory, and copying. DO NOT DISCONNECT (may take 10+ seconds)...')
        
        # The bootloader is now running completely offline doing heavy lifting.
        # We must give it a massive timeout (e.g., 30 seconds) to finish Phase 4 and 5.
        wait_for_single_byte_packet(BL_PACKET_UPDATE_SUCCESSFUL_DATA0, timeout_sec=30.0)
        Logger.success("Firmware update complete!")

    except Exception as e:
        Logger.error(f"Fatal error: {e}")
    finally:
        uart.close()

if __name__ == '__main__':
    main()