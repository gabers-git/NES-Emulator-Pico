# NES Emulator for Raspberry Pi Pico 2

A small Pico SDK emulator targeting Raspberry Pi Pico 2 and a 240x320 ST7789
SPI display. Yes this was all vibecoded, I was bored don't judge. The screen is driven in landscape orientation at 320x240, with the
256x240 NES image centered horizontally. The first core supports iNES mapper 0
(NROM) and mapper 4 (MMC3), a software-rendered background and sprites, and one
NES controller mapped to eight GPIO buttons. MMC3 PRG/CHR banking, PRG RAM,
mirroring, and scanline IRQs are implemented, but IRQ timing is approximate.
This is an instruction-stepped core rather than a cycle-accurate emulator;
audio, four-screen mirroring, advanced PPU timing effects, and other cartridge
mappers are not implemented.

Core 1 renders scanlines while core 0 advances the emulator. Sprite candidates
are checked against current OAM on each scanline, and rendering enforces the NES
eight-sprites-per-line limit. PIO streams RGB565 pixels over the display's
existing SCK and MOSI pins; SPI remains responsible for display commands.

## Build

Install the Raspberry Pi Pico SDK 2.x and ARM GNU toolchain, then set
`PICO_SDK_PATH` to the SDK directory. To build without a game ROM:

```sh
cmake -S . -B build -DPICO_BOARD=pico2
cmake --build build
```

To embed a ROM, place it at `roms/game.nes` before configuring, or pass
`-DNES_ROM=/path/to/game.nes`. Python 3 is needed only for ROM embedding. The
build produces `build/nes_pico.uf2`; hold BOOTSEL while connecting the Pico 2
over USB, then copy the UF2 to the mounted drive.

The system clock defaults to 150 MHz. On the tested board, configuring with
`-DNES_SYS_CLOCK_KHZ=160000` sets the regulator to 1.15 V and improves SMB3
performance to about 61 FPS while keeping the PIO display clock near 62.4 MHz.
This is an overclock; return to 150000 if a board is unstable.

## Default wiring

| ST7789 / button | Pico 2 GPIO |
| --- | ---: |
| TFT SCK | 18 |
| TFT MOSI / SDA | 19 |
| TFT CS | 17 |
| TFT D/C | 16 |
| TFT RESET | 20 |
| TFT VCC, GND | Match the module's voltage requirements |
| A, B, Select, Start | 2, 3, 4, 5 |
| Up, Down, Left, Right | 6, 7, 8, 9 |

Buttons connect their GPIO to GND when pressed; internal pull-ups are enabled.
The display configuration lives in `src/config.h`. Set the panel offsets there
if the active 320x240 area does not start at (0,0). Do not connect a 5V logic
signal to a Pico GPIO.

The display defaults to RGB channel order. If red and blue appear swapped,
change `NES_TFT_BGR` in `src/config.h` to `1`.

ST7789 modules differ in pin labels, offsets, and supported supply voltage.
Connect the module's `SDA` pin to MOSI; MISO is not used. The module needs a
common ground with the Pico.

## Host core checks

The CPU, PPU, cartridge bus, and focused host checks can be compiled without the
Pico SDK:

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic -Isrc \
	tests/core_tests.cpp src/cpu6502.cpp src/ppu.cpp src/nes.cpp \
	-o /tmp/nes_core_tests
/tmp/nes_core_tests
```
