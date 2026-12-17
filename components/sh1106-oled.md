# SH1106 OLED module

The VOX-01 prototype uses a monochrome 1.30-inch, 128 × 64 I²C OLED to
show the selected phrase and render status. The SH1106 controller has
132 × 64 bits of display RAM. The firmware uses a two-column offset to
align the visible panel. See the [driver](../main/display/sh1106.cpp)
and the [SH1106 datasheet](https://resource.heltec.cn/download/oled/SH1106_V2.3.pdf).

The [MVP1 board configuration](../main/board/board.hpp) sets a 180°
rotation. The driver applies it at startup through the SH1106 segment
remap and COM scan direction commands.

## Wiring

| OLED | ESP32-S3 |
| --- | --- |
| `SDA` | `GPIO8` |
| `SCL` | `GPIO9` |
| `GND` | Common ground |
| `VCC` | `3V3` if supported by the breakout |

Read the module silkscreen before connecting power. SDA and SCL need
pull-ups to 3.3 V. Check whether the breakout already provides pull-ups.

VOX-01 uses I²C at 100 kHz. The driver tries the 7-bit address `0x3c`
first and falls back to `0x3d`. The prototype answered at `0x3c`.
See [board settings](../main/board/board.hpp) and
[on-device observations](../docs/PLAN.md#standalone-text-llm-experiment--active).
