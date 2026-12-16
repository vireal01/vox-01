# ESP32-S3 development board

The ESP32-S3 runs the VOX-01 firmware, reads BOOT, drives the OLED and
prepares speech as digital PCM. It uses an external DAC for analog audio.

## Board identification

The supplied hardware reference identifies a diymore dual-USB-C dev
board with two 22-position headers, approximately 57 × 28 mm. Those
details come from the seller. The dev-board schematic and exact PCB
revision remain unverified. A VOX-01 boot log confirmed the 16 MiB flash
and 8 MiB PSRAM configuration used by WROOM-1-N16R8. The seller also
lists a different N8R2 variant. [Seller listing](https://es.aliexpress.com/item/1005009330328373.html) · [Hardware verification](../docs/PLAN.md#m0-hardware-bring-up--complete)

| Property | Specification |
| --- | --- |
| CPU | Dual-core Xtensa LX7, up to 240 MHz |
| Memory | 512 KiB on-chip SRAM, 16 MiB Quad SPI flash, 8 MiB octal PSRAM for N16R8 |
| GPIO | 3.3 V logic |
| Wireless | 2.4 GHz Wi-Fi and Bluetooth LE |
| USB | Native full-speed USB and a separate USB-to-UART port on the supplied board layout |
| Controls | BOOT on GPIO0 and RST/EN |

[Espressif module datasheet](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf)

## Seller header reference

Component side facing you, antenna up, USB-C ports down. The row numbers
are positions on the headers. Check the silkscreen on the physical board
before relying on this seller-derived layout.

| Row (top → bottom) | Left header | Right header |
|---:|---|---|
| 1 | 3V3 | GND |
| 2 | 3V3 | GPIO43 / U0TXD |
| 3 | RST / EN | GPIO44 / U0RXD |
| 4 | GPIO4 | GPIO1 |
| 5 | GPIO5 | GPIO2 |
| 6 | GPIO6 | GPIO42 / MTMS |
| 7 | GPIO7 | GPIO41 / MTDI |
| 8 | GPIO15 | GPIO40 / MTDO |
| 9 | GPIO16 | GPIO39 / MTCK |
| 10 | GPIO17 | GPIO38 |
| 11 | GPIO18 | GPIO37 |
| 12 | GPIO8 | GPIO36 |
| 13 | GPIO3 | GPIO35 |
| 14 | GPIO46 | GPIO0 / BOOT |
| 15 | GPIO9 | GPIO45 |
| 16 | GPIO10 | GPIO48 / RGB |
| 17 | GPIO11 | GPIO47 |
| 18 | GPIO12 | GPIO21 |
| 19 | GPIO13 | GPIO20 / USB D+ |
| 20 | GPIO14 | GPIO19 / USB D− |
| 21 | 5Vin | GND |
| 22 | GND | GND |

Native USB uses GPIO19 for D− and GPIO20 for D+. GPIO21 is a general-purpose
pin. Leave GPIO35–37 free on the N16R8 module because they are used by octal
PSRAM. GPIO0, GPIO3, GPIO45 and GPIO46 are sampled at reset.
[Espressif GPIO reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/peripherals/gpio.html)

## VOX-01 connections and power

- BOOT is active low on GPIO0. UART0 uses GPIO43 for TX and GPIO44 for RX.
- See the [SH1106](sh1106-oled.md) and [PCM5102A](pcm5102a.md) pages for
  peripheral wiring. The current assignments are in
  [board.hpp](../main/board/board.hpp).
- Power the development board using one USB-C cable for bring-up.
  Verify the board's power paths before using a second supply. Peripherals
  share ground and use 3.3 V digital signals.
- See the [README](../README.md#wire-flash-and-monitor) for flashing and
  identifying the serial port.
