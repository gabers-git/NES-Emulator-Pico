#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

class Cartridge;

class Ppu {
public:
    static constexpr int Width = 256;
    static constexpr int Height = 240;

    Ppu();
    void reset();
    bool clock(int cycles);
    bool frameReady() const;
    void clearFrameReady();
    void setPioPixelEncoding(bool enabled);
    void enableAsyncRendering();
    std::uint32_t takeRenderTimeUs();
    void setFrameOutput(std::uint16_t* output);
    std::uint8_t cpuReadRegister(std::uint16_t address);
    void cpuWriteRegister(std::uint16_t address, std::uint8_t value);
    void dmaWrite(std::uint8_t value);
    void render(std::uint16_t* output);
    void setMirroring(bool vertical);
    void loadChr(const std::uint8_t* data, std::size_t size, bool writable);
    void setChrBanks(const std::array<std::uint16_t, 8>& banks);
    bool consumeNmi();
    std::uint8_t readMemory(std::uint16_t address);
    void setCartridge(Cartridge* cartridge);

private:
    std::array<std::uint8_t, 0x1000> nametable_{};
    std::array<std::uint8_t, 32> palette_{};
    std::array<std::uint8_t, 256> oam_{};
    std::uint64_t onScreenSprites_ = 0;
    std::array<std::uint8_t, 0x2000> chr_{};
    std::array<std::size_t, 8> chrBankOffsets_{};
    std::array<std::uint16_t, 8 * 64 * 8> decodedChrRows_{};
    std::array<std::array<std::array<std::uint16_t, 4>, 256>, 4> backgroundPixelColors_{};
    std::array<std::array<std::uint8_t, 256>, 4> backgroundOpaqueMasks_{};
    std::array<std::uint16_t, 256 * 240> framePixels_{};
    std::array<std::uint16_t, 32> paletteColors_{};
    std::uint16_t* frameOutput_ = nullptr;
    const std::uint8_t* chrRom_ = nullptr;
    std::size_t chrRomSize_ = 0;
    std::uint8_t control_ = 0;
    std::uint8_t mask_ = 0;
    std::uint8_t status_ = 0;
    std::uint8_t oamAddress_ = 0;
    std::uint8_t openBus_ = 0;
    std::uint8_t readBuffer_ = 0;
    std::uint16_t vramAddress_ = 0;
    std::uint16_t tempAddress_ = 0;
    std::uint8_t fineX_ = 0;
    bool writeSecond_ = false;
    bool verticalMirroring_ = true;
    bool chrWritable_ = true;
    bool nmiPending_ = false;
    bool scanlinePending_ = true;
    int dot_ = 0;
    int scanline_ = 0;
    std::uint64_t frameCount_ = 0;
    std::uint32_t renderTimeUs_ = 0;
    bool frameReady_ = false;
    bool pioPixelEncoding_ = false;
    bool asyncRendering_ = false;
    bool renderJobPending_ = false;
    Cartridge* cartridge_ = nullptr;

    void waitForRender();
    void scheduleRenderScanline(int y);
#ifdef PICO_ON_DEVICE
    static void renderWorker();
#endif
    std::uint16_t mirrorNametable(std::uint16_t address) const;
    void incrementScrollY();
    void copyHorizontalScroll();
    void copyVerticalScroll();
    std::uint8_t patternRead(std::uint16_t address) const;
    void patternWrite(std::uint16_t address, std::uint8_t value);
    void decodeChrRow(std::size_t slot, std::size_t tile, std::size_t row);
    void decodeChrSlot(std::size_t slot);
    void rebuildChrRows();
    std::uint8_t paletteRead(std::uint16_t address) const;
    void updatePaletteColors();
    void renderScanline(int y);
    void writeMemory(std::uint16_t address, std::uint8_t value);
};