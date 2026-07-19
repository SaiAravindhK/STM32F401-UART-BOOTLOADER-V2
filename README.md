# Bare-Metal STM32 UART Bootloader with External SPI Flash Staging Architecture

A custom, bare-metal serial bootloader and application architecture for the Nucleo-F401RE.

This project implements a UART bootloader with external firmware staging using a dual-memory architecture. Firmware is first downloaded to an external GD25Q128 SPI flash chip, validated for integrity using the STM32 hardware CRC peripheral, and only then copied to the internal STM32 memory. It is implemented entirely through direct register-level programming, without relying on the STM32 HAL or vendor middleware.

### Execution Proof

![UART Transmission Logs](docs/python_script_logs.png)

*Host script successfully negotiating the custom UART handshake and transferring the payload.*

## Hardware & Toolchain

* **Target MCU:** STM32F401RE (ARM Cortex-M4)
* **External Storage:** GD25Q128 (16 MB SPI NOR Flash)
* **Clock Speed:** 84 MHz (Maximum supported using PLL)
* **Toolchain:** `arm-none-eabi-gcc`
* **Languages:** Bare-metal C (Device), Python 3.x (Host)

## Implemented From Scratch

* USART interrupt-driven driver (no HAL)
* High-speed blocking SPI driver with hardware timeouts
* External SPI flash erase and page-program routines
* Internal flash erase and programming routines
* Custom power-of-two ISR ring buffer
* Bootloader state machine and custom packet protocol
* Python host updater script

## Repository Structure

```text
STM32F401-UART-BOOTLOADER-V2/
├── F401_Bootloader_v2/      # Executes at 0x08000000. Handles UART RX, SPI staging, validation, and application handoff.
├── F401_Application/        # Executes at 0x08008000. Target application firmware.
└── fw-updater/
    ├── fw-updater.py        # Host utility. Performs binary preparation, CRC calculation, and UART transfer.
    └── F401_Application.bin # Application image transmitted to the target.
```

*Note: The bootloader project utilizes an IDE-level linked resource to share the Application's `Core/` directory.*

## Flash Memory Architecture

```text
Internal Flash (512 KB)

0x08000000
+---------------------------+
| Bootloader (32 KB)        |
| Sector 0 & 1              |
+---------------------------+ 0x08008000
| Application               |
| ├─ Vector Table           |
| ├─ FWINFO Metadata        |
| └─ Application Code       |
+---------------------------+
0x08080000


External SPI Flash (16 MB)

0x00000000
+---------------------------+
| Staged Firmware Image     |
|                           |
|                           |
+---------------------------+
0x01000000
```

## Core Engineering Implementations

| Subsystem | Implementation Details |
| :--- | :--- |
| **External SPI Staging** | Delays modification of the internal application until the staged image has been successfully received and validated. The payload is staged externally over SPI2 before the internal flash is modified. |
| **Bootloader Timeout** | A non-blocking `simple_timer` backed by the ARM SysTick hardware counter. If no packets are received for 5000 ms, the bootloader aborts the update and returns to its initial state. |
| **Cortex-M4 Execution Handoff** | Executes a clean CPU context switch to the application by tearing down UART and SPI peripherals, restoring GPIOs to their reset state, relocating `SCB->VTOR`, loading the application's Main Stack Pointer (MSP), and branching to the application's reset handler. |
| **ISR Ring Buffer** | Custom circular buffer sized to 128 bytes (a power of two). Read and write indices wrap using bit masking (`index & 127`), avoiding explicit modulo arithmetic while keeping the interrupt handler simple and deterministic. |
| **Streaming Hardware CRC Validation** | Streams chunked data directly from the external SPI flash into the STM32 hardware CRC peripheral, allowing the staged image to be validated without buffering the entire image in RAM. |

## System Architecture & Operational Flow

The serial update process is divided into four distinct phases, governed by a custom ACK/NACK UART protocol.

### Phase 1: Payload Preparation (Host PC / Python)

Before transmission, the host script calculates the metadata required for the bootloader to validate the firmware after reception.

```text
[Load firmware.bin to RAM]
          │
          ▼
[Calculate File Size] ──► [Inject Size into FWINFO_LENGTH_OFFSET]
          │
          ▼
[Calculate Full CRC32] ─► [Inject Signature into FWINFO_CRC32_OFFSET]
          │
          ▼
(Ready for UART Transmission)
```

### Phase 2: The Handshake (PC ↔ MCU)

The bootloader verifies device compatibility and firmware size before erasing the external staging area.

```text
       [HOST PC]                                       [STM32 MCU]
           │                                                │
[Send SYNC (0xC4 0x55 0x7E 0x10)] ────────► [BL_State_Sync: Wait for SYNC]
           │                                                │
[Wait for SYNC_OBSERVED] ◄───────────────── [Reply: SYNC_OBSERVED (0x20)]
           │                                                │
[Send FW_UPDATE_REQ] ─────────────────────► [BL_State_WaitForUpdateReq]
           │                                                │
[Wait for UPDATE_RES] ◄──────────────────── [Reply: FW_UPDATE_RES (0x37)]
           │                                                │
[Wait for DEVICE_ID_REQ] ◄───────────────── [BL_State_DeviceIDReq]
           │                                                │
[Send DEVICE_ID (0x42)] ──────────────────► [BL_State_DeviceIDRes: Check ID == 0x42]
           │                                                │ (If wrong -> Abort)
           │                                                ▼
[Wait for FW_LENGTH_REQ] ◄───────────────── [BL_State_FWLengthReq]
           │                                                │
[Send FW_LENGTH] ─────────────────────────► [BL_State_FWLengthRes: Check Length <= 512 KB]
           │                                                │ (If wrong -> Abort)
           │                                                ▼
[Wait for READY_FOR_DATA]                   [BL_State_EraseExtMem]
           │                                └──► [Erase External SPI Flash]
           │                                                │
           ◄─────────────────────────────── [Reply: READY_FOR_DATA (0x48)]
```

### Phase 3: Data Transfer

Firmware is packetized by the host, validated using CRC8, and written directly into external SPI flash.

```text
[Slice 16 Bytes of Firmware]
           │
[Wrap in Envelope] (Length + Data + CRC8)
           │
           ▼
[Transmit over UART] ─────────────────────► [USART2_IRQHandler: Push to Ring Buffer]
           │                                                │
           │                              [comms_update(): Validate CRC8]
           │                               ├── Fail: Fire RETX (0x19) ─► (PC Resends)
           │                               └── Pass: Fire ACK (0x15)  ◄─ (PC Continues)
           │                                                │
           │                                                ▼
[Wait for READY_FOR_DATA] ◄──────────────── [BL_State_ReceiveFirmware]
           │                               ├──► [flash_page_program(): Write chunk to SPI Flash]
           │                               └──► [bytes_written += 16]
           │                                                │
[Loop until complete] ◄─────────────────────────────────────┘
           │
           ▼
(MCU disconnects and processes the staged image)
```

### Phase 4: Validation, Image Copy & Application Launch

The staged firmware is validated, copied into internal flash, and executed.

![Silicon Memory Validation](docs/Memory_browser.png)

*STM32CubeIDE Memory Browser confirming the `0xDEADC0DE` sentinel and application data programmed into Internal Flash Sector 2 (`0x08008000`).*

```text
[Run BL_State_ValidateExtMem]
│  ├── Read FWINFO_SENTINEL from SPI Flash
│  └── hw_crc_stream_accumulate() computes CRC over staged image
│
├── CRC Validation Fails
│      └── bootloading_fail()
│            └──► Internal application remains untouched
│
└── CRC Matches Expected Value
       └── BL_State_EraseApplication
             │
             ▼
           BL_State_WriteApplication
             │
             ▼
      (Copy SPI Flash → Internal Flash)
             │
      Send UPDATE_SUCCESSFUL
             │
      uart_teardown()
      ext_flash_teardown()
      gpio_teardown()
             │
             ▼
         jump_to_main()
         ├── Load MSP
         ├── Load Reset Handler
         ├── Relocate SCB->VTOR
         ├── Set MSP
         └── Branch to Application
```

## Production Considerations

This project focuses on the core bootloader architecture. Production deployments would typically add:

* Cryptographic authentication (e.g., ECDSA) to verify firmware authenticity
* Encrypted firmware transport and storage
* Dual-bank or A/B updates with rollback support
* Support for additional transport interfaces (USB, CAN, Ethernet, etc.)
* Delta firmware updates to reduce transfer size

## References & Acknowledgments

* **STMicroelectronics STM32F401RE Datasheet:** Hardware specifications and memory mapping.
* **STMicroelectronics RM0368 Reference Manual:** ARM Cortex-M4 register-level architecture.
* **ARM Cortex-M4 Devices Generic User Guide:** Core peripherals (NVIC, SysTick) and CPU behavior.
* The state machine architecture and communication flow were heavily inspired by the **Low Byte Productions Bare-Metal Series**:
  https://github.com/lowbyteproductions/bare-metal-series