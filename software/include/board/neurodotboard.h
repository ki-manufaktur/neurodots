#ifndef _NEURODOTBOARD_H
#define _NEURODOTBOARD_H

// Board identification
#define NEURODOTS_BOARD
#ifndef NEURODOTS_HW_REV
#define NEURODOTS_HW_REV 2
#endif

// --- UART (unused on Rev 2.0, kept for Pico SDK defaults) ---
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 0
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 1
#endif

// --- I2C (unused on Rev 2.0, kept for Pico SDK defaults) ---
#ifndef PICO_DEFAULT_I2C
#define PICO_DEFAULT_I2C 0
#endif
#ifndef PICO_DEFAULT_I2C_SDA_PIN
#define PICO_DEFAULT_I2C_SDA_PIN 4
#endif
#ifndef PICO_DEFAULT_I2C_SCL_PIN
#define PICO_DEFAULT_I2C_SCL_PIN 5
#endif

// --- FLASH: U2 = W25Q128JVSIQ (16 MB QSPI NOR Flash) ---
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1

#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif

#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

// --- XOSC startup delay (Y1 = 12 MHz X322512MSB4SI) ---
#ifndef PICO_XOSC_STARTUP_DELAY_MULTIPLIER
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 64
#endif

#ifndef PICO_RP2040_B0_SUPPORTED
#define PICO_RP2040_B0_SUPPORTED 1
#endif

// --- Neurodots Rev 2.0 hardware pins ---
#define NEURODOTS_BTN_PIN    12  // SW1 tactile pushbutton (active-LOW to GND)
#define NEURODOTS_WS2812_PIN 26  // U3 74AHCT1G125 non-inverting buffer -> D1..D32 SK6812MINI-HS

#endif // _NEURODOTBOARD_H
