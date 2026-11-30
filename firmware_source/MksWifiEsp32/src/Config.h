// Configuration for the MKS WiFi firmware on ESP32 modules

#ifndef CONFIG_H_INCLUDED
#define CONFIG_H_INCLUDED



//#define SPI_DEBUG
#define SHOW_PASSWORDS

// Define the maximum length (bytes) of file upload data per SPI packet. Use a multiple of the SD card file or cluster size for efficiency.
// ************ This must be kept in step with the corresponding value in RepRapFirmwareWiFi *************
////const uint32_t maxSpiFileData = 2048;

// Define the SPI clock frequency
// The SAM occasionally transmits incorrect data at 40MHz, so we now use 26.7MHz.
//const uint32_t spiFrequency = 27000000;     // This will get rounded down to 80MHz/3
////const uint32_t spiFrequency = 16000000;     // This will get rounded down to 80MHz/5
//const uint32_t spiFrequency = 10000000;     // This will get rounded down to 80MHz/8
//const uint32_t spiFrequency = 8000000;     // This will get rounded down to 80MHz/10
//const uint32_t spiFrequency = 4000000;     // This will get rounded down to 80MHz/20

// Pin numbers
//const int SamSSPin = 15;          // GPIO15, output to SAM, SS pin for SPI transfer
// Handshake lines to the printer. The MKS modules use GPIO0 and GPIO4.
#ifndef ESP_REQ_PIN
  #define ESP_REQ_PIN    0  // Output: the module has a frame to send
#endif
#ifndef MCU_READY_PIN
  #define MCU_READY_PIN  4  // Input: low when the printer is ready to receive
#endif
const int EspReqTransferPin = ESP_REQ_PIN;
const int McuTfrReadyPin = MCU_READY_PIN;

/**
 * The serial link to the printer. On the BTT ESP32E module it is UART0, on the module's
 * TX and RX pins (GPIO1, GPIO3). On an ESP32 board with a USB serial chip, UART0 is
 * also wired to that chip; use UART2 there (for example RX GPIO16, TX GPIO17) and
 * keep USB free. Its rate while a file is being sent is fixed by the printer's firmware
 * (Marlin's MKS WiFi code switches to 1958400).
 */
#ifndef PRINTER_SERIAL
  #define PRINTER_SERIAL  Serial
  #define PRINTER_RX_PIN  3
  #define PRINTER_TX_PIN  1
#endif
#define UART_BAUD       115200
#define UART_FILE_BAUD  1958400
#define UART_RX_BUFFER  2048

/**
 * Decode Prusa binary G-code (.bgcode) uploads and store them as plain G-code (.gcode),
 * for printers whose firmware can't read .bgcode. A printer that reports
 * "Cap:BINARY_GCODE:1" in its M115 reply gets the file as it was sent.
 * Set to 0 to store every .bgcode upload unchanged. That also saves about 4.5 KB
 * of RAM during an upload.
 */
#ifndef BGCODE_DECODE
#define BGCODE_DECODE 1
#endif

#endif



