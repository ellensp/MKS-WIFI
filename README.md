# This fork: upload straight from PrusaSlicer

This fork adds upload interfaces that slicers already know, so a file can be sent to the printer's SD card (and started) from the slicer with no plug-in.

## What is added

- **OctoPrint upload.** `GET /api/version` and `POST /api/files/local` (multipart form with `file`, and optionally `print=true`). In PrusaSlicer choose the host type *OctoPrint* and enter the module's IP address. No API key is checked.
- **PrusaLink upload.** `PUT /api/v1/files/<storage>/<file name>`, with `Print-After-Upload: ?1` to start the print. In PrusaSlicer choose the host type *PrusaLink*.
- **Print after upload.** For both, the module selects and starts the file with `M23` and `M24` once the upload is complete.
- **Binary G-code (.bgcode).** A `.bgcode` upload is decoded in the module as it arrives and stored on the card as plain G-code, in a file named `.gcode`. The printer's firmware needs no bgcode support. If the printer reports `Cap:BINARY_GCODE:1` in its `M115` reply, the file is stored as it was sent.
- The original `POST /upload?X-Filename=<name>` (PrusaSlicer host type *MKS*, Cura MKS plug-in) still works.
- **MAC address.** The status the module sends to the printer includes the MAC address of the interface in use, for printer firmware that shows it.

Not included: printer status or job control through the OctoPrint or PrusaLink interfaces (`/api/printer`, `/api/job`). Only upload and print-after-upload are there.

## Pronterface over TCP

The module accepts raw G-code over TCP port `8080`. In Pronterface, connect to the module's IP address and port `8080`; the baud-rate setting does not affect a TCP connection. The ESP32 keeps an incomplete command until its line ending arrives, since a TCP read can contain part of a G-code line.

Full command replies also require Marlin-side MKS Wi-Fi reply routing. The MKS module is not a Marlin serial host port, so stock Marlin does not automatically send queued-command output such as `M114` back over the Wi-Fi link. The companion Marlin changes are separate from this repository. Only one TCP client is supported at a time.

## Fixes

- A file smaller than one fragment (about 1 KB) could be sent without its end-of-file mark, which left the printer waiting for more data. The end is now marked reliably.
- File names are shortened to 29 characters, keeping the extension. Marlin releases up to 2.1.3 hold the name in 30-byte buffers and can reset on a longer one.
- An HTTP reply to an upload is sent only after the printer has closed the file, so a request that follows straight away (another upload, or `M23`) finds the printer ready.
- An upload is reported as successful only when the printer says the file was saved, if the printer's firmware reports that. Marlin does once it has [the matching change](https://github.com/MarlinFirmware/Marlin/pulls?q=is%3Apr+%22Tell+the+MKS+WiFi+module+how+an+upload+ended%22). The printer sends exception code 3 when it accepts a transfer, then code 2 (saved) or 1 (failed) when it ends. With firmware that sends no code 3, the reply is as before.
- A module that can't join its network starts an access point of its own (`MKSWIFI` and four characters). A request from the printer to list nearby networks used to switch that access point off, leaving the module unreachable while it still reported itself connected, with the address 0.0.0.0. The access point now stays up during the scan.
- The serial link changes to the file-transfer rate only when there is a fragment to send. It used to change right after the first frame, and anything the printer said about that frame was lost.

## Firmware files

`firmware_release/` holds two builds of this fork, version `C1.3.2_261222`:

| File | Binary G-code uploads |
| --- | --- |
| `MksWifi.bin` | decoded and stored as plain G-code |
| `MksWifi_no_bgcode.bin` | stored unchanged |

These two are for the ESP8266 module. `firmware_release/esp32/MksWifi.bin` is the same version for ESP32 modules (see [ESP32 port](#esp32-port)).

Use `MksWifi_no_bgcode.bin` only if you want `.bgcode` files kept as they are. **Rename it to `MksWifi.bin` before copying it to the card**; the printer only looks for that name.

To install:

1. Copy `MksWifi.bin` to the root of the printer's SD card.
2. Restart the printer. Marlin sends the file to the module at startup and then renames it to `MKSWIFI.CUR`. With the card already in the printer, `M587 U` does the same without a restart.
3. Open `http://<module IP>/api/version` in a browser. A reply starting `{"api":"0.1"` means the new firmware is running.

To build your own, the option is `BGCODE_DECODE` in `firmware_source/MksWifi/Config.h` (1 by default, 0 to store `.bgcode` unchanged).

Tested on an MKS Robin Nano V3 with the MKS ESP8266 module and Marlin, with PrusaSlicer's OctoPrint, PrusaLink and MKS host types.

The decoder uses [heatshrink](https://github.com/atomicobject/heatshrink) (ISC licence, see `firmware_source/MksWifi/heatshrink_LICENSE`).

## ESP32 port

`firmware_source/MksWifiEsp32/` is the same firmware for ESP32 modules, such as the BTT ESP32E and other ESP32-WROOM boards. It speaks the same protocol to the printer and has the same upload interfaces: OctoPrint, PrusaLink, MKS `/upload`, and `.bgcode` decoding. The protocol, upload and bgcode code is shared with the ESP8266 sketch in `firmware_source/MksWifi/`.

**Status:** tested on a BTT ESP32 WiFi module (ESP32-WROOM-32U) on a BTT SKR 3, and with an MKS TinyBee (ESP32-WROOM-32U) standing in for a module on the WiFi headers of an MKS Robin Nano V3 and a BTT SKR 3, all running Marlin. All four upload types store the file intact, and `.bgcode` uploads up to 5.7 MB arrive decoded.

`firmware_release/esp32/MksWifi.bin` is a ready-made build. It is the module's whole flash from address 0: bootloader, partition table and application, for a 4 MB module. Three ways to install it:

- **From the printer's SD card**, if the printer's Marlin can flash ESP32 modules: copy the file to the root of the card as `MksWifi.bin` and restart the printer, or send `M587 U`. A Marlin without ESP32 support fails to update the module and leaves it unchanged.
- **From the module's web page**, if the module already runs this firmware, version C1.3.2 or later: open the module's address in a browser, choose the file under "wifi firmware" and press "update". The module restarts with the new version, which the page shows under "Update". Keep the file name `MksWifi.bin`. Earlier versions answer "File error" to this file.
- **With a serial adapter**, with the module in download mode: `esptool.py --chip esp32 write_flash 0x0 MksWifi.bin`.

To build your own with [PlatformIO](https://platformio.org/) and flash it over the module's USB or serial adapter:

```
cd firmware_source/MksWifiEsp32
pio run -e esp32 -t upload
```

The module starts as an access point named `MKSWIFI` plus four hex digits, at `192.168.4.1`.

Pins are set in `src/Config.h`, or with build flags as the `tinybee` environment in `platformio.ini` does:

| Setting | Default | Use |
| --- | --- | --- |
| `PRINTER_SERIAL`, `PRINTER_RX_PIN`, `PRINTER_TX_PIN` | `Serial`, GPIO3, GPIO1 | serial link to the printer |
| `MCU_READY_PIN` | GPIO4 | input, low when the printer is ready to receive |
| `ESP_REQ_PIN` | GPIO0 | output, the module has a frame to send |

On a board with a USB serial chip, UART0 is also wired to that chip, so use another UART for the printer. The `tinybee` environment does this for an MKS TinyBee wired from its EXP2 header:

| TinyBee EXP2 | Printer WiFi header |
| --- | --- |
| pin 3 (GPIO14, RX) | TX |
| pin 6 (GPIO23, TX) | RX |
| pin 1 (GPIO19, ready) | IO1 |
| GND | GND |

Leave EXP2 pin 2 (GPIO18, the request line) unconnected: Marlin doesn't read the module's request line. Take the SD card out of the TinyBee, since these pins are also its SD card's.

Two things in the ESP32 Arduino core (3.0.4) needed a workaround:

- **`WebServer` drops the URL arguments of a request whose body is read raw**, so `/upload?X-Filename=<name>` had no file name. `lib/WebServer` is a copy of the core's library with one added line in `src/Parsing.cpp` (see its README).
- **The file-transfer baud rate was 2% off.** A UART started at 1 Mbaud or less keeps a 1 MHz clock, and a later change to 1958400 gives 2000000. The printer then receives none of the file. The UART is started at 1958400 and then set to 115200, which selects the 80 MHz clock.

Not included: the web pages the ESP8266 firmware serves from its file system. The upload interfaces don't need them.

The rest of this page is Makerbase's original README.

# Features
Based on ESP8266 WIFI Module, Makerbase develp more useful function facing to the 3d printing:

- Under local area network(LAN), using RepetierHost/pronterface,etc. 

    As long as the IP and port of the wifi module are connected to the host computer, controling the printer can be realized without using a USB cable.

- Under local area network(LAN), using Cura slicer.

  Makerbase has developed the Cura plug-in——MKS Plugin, which can be used to transfer files and control printers after being installed on Cura. Since then, after slicing on Cura, the gcode file can be directly transmitted to the printer wirelessly, and the transmission speed is normally 100kBytes/s, which is very convenient.
  
- Control and monitor the printer through the MKS Cloud

  Makerbase has specially developed cloud services for 3D printers and relative mobile apps, which not only provide model storage functions, but also support MKS WIFI link functions in the background. Users can upload model files to the server for free, or directly use the above model files.
Using the mobile APP (MKS CLOUD), users can transfer the cloud model to the SD card or USB on the printer, and remotely control and monitor the printer.


# Hardware #
Mks wifi has two types so far: mks robin wifi and mks tft wifi, actually they are the same eletronic connect with mcu of the host-board, just using different sockets. The wifi module is designed to connect to host-board with the following signals:
 - Uart Tx/Rx : for uart data transferring
 - Reset : for reseting the wifi by the host-board
 - GPIO4 : for the wifi module to read whether the host-board is ready to receive data on serial(low level valid)
 - GPIO0 : for switching the wifi module to boot mode(high level) or firmware flash mode(low level) by the host-board
 
For more details, you can refer to :[MKS WIFI hardware](https://github.com/makerbase-mks/MKS-WIFI/tree/master/hardware)

# Firmware #
## Release ##
In the past, mks wifi firmware was released together with mks-robin or mks-tft firmware. In order to facilitate downloading, the wifi firmware version was pulled out separately from V1.0.4.

## How to compile ##
1. Install the Arduino IDE at the 1.6.8 level or later. [Arduino website](https://www.arduino.cc/en/software).
2. Download the esp8266 core for arduion. As the core we use is based on [Duet3D's version](https://github.com/Duet3D/CoreESP8266), and have little modifation. So  using the [Esp8266 core official](https://github.com/esp8266/Arduino) may cause compile errors. Please directly download the [esp8266 core on MKS Github](https://github.com/makerbase-mks/Esp8266-Core-For-Arduino) to the arduino data path, eg, "C:\Users\xxx\AppData\Local\Arduino15\packages\esp8266\hardware\esp8266".
3. Open Arduino IDE, open the MKS WIFI project
4. Config the Tools menu:
 - Tools > select "Generic ESP8266 Module"
 - Tools > Flash Mode > select "DOUT"
 - Tools > Flash Size > select "4M(3M SPIFFS)"
 other options can be default.
5. Click the Compile button and wait it finish
6. If you connect the wifi module to PC, you can use the upload function of Arduino to flash the firmware; if not, you can directly copy the ".bin" file to the sd card, insert to the MKS robin series or TFT series board, it can automatically update the wifi firmware.
  ** Hint: to export the "*.bin" file, you can click the Sketch > Export compiled Binary on Arduino, the ".bin" file will be exported to the project directory, remember rename the file to "MksWifi.bin" before copy it to sdcard.

## About the communication between the Wifi module and Host MCU ##
Please refer to the document:https://github.com/makerbase-mks/MKS-WIFI/blob/master/Transfer%20protocal%20%20between%20ESP%20and%20MCU.docx

# Compatibility with esp3d ?
Esp3d is a well known wifi project in 3d printing , too. If you are using MKS Robin series or MKS TFT series, mks wifi firmware can make the transfer speed up to 100KBytes/s. If you are using other 2560 series board, Esp3d firmware is more suitable. Esp3d firmware also can runs on MKS WIFI hardware, but, the interface needs to be transferred to the AUX-1.

## NEWS ##

** V1.0.4 **

1. Optimize the socket communication, realize wireless control and printing using RepetierHost/pronterface etc.
2. Fix serval bugs.

## How to update ##

- Extract the zip package and you will get a file of "mkswifi.bin"
- Copy "mkswifi.bin" to the sdcard
- Insert sdcard to the relative board(Robin series and mks tft series)
- Reboot the board, firmware will updated automatically

## Note
- Thank you for using MKS products. If you have any questions during use, please contact us in time and we will work with you to solve it.
- For more product dynamic information and tutorial materials, you can always follow MKS's Facebook/Twitter/Discord/Reddit/Youtube and Github. Thank you!
- MKS Github: https://github.com/makerbase-mks  
- MKS Facebook: https://www.facebook.com/Makerbase.mks/  
- MKS Twitter: https://twitter.com/home?lang=en  
- MKS Discord: https://discord.gg/4uar57NEyU
- MKS Reddit: https://www.reddit.com/user/MAKERBASE-TEAM/ 
![mks_link](https://user-images.githubusercontent.com/12979070/149612539-d630dc46-a1b8-4696-a534-2ab1ad050462.png)


