Put one legally obtained iNES `.nes` ROM here and name it `game.nes`. The ROM is
embedded in the firmware image at build time. The initial core supports mapper 0
(NROM) with one or two PRG banks and either CHR-ROM or CHR-RAM; it does not load
ROMs from an SD card or support other mappers.