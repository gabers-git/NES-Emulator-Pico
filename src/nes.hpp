#pragma once

#include "cpu6502.hpp"
#include "ppu.hpp"
#include "cartridge.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

class Nes final : public CpuBus {
public:
    Nes();
    bool loadRom(const std::uint8_t* data, std::size_t size);
    bool hasRom() const;
    void reset();
    void setFrameOutput(std::uint16_t* output);
    void setPioPixelEncoding(bool enabled);
    void enableAsyncRendering();
    void runFrame(std::uint8_t buttons);
    void renderFrame(std::uint16_t* output);
    std::uint32_t takePpuRenderTimeUs();

    std::uint8_t cpuRead(std::uint16_t address) override;
    void cpuWrite(std::uint16_t address, std::uint8_t value) override;
    std::uint8_t cpuReadFast(std::uint16_t address);
    void cpuWriteFast(std::uint16_t address, std::uint8_t value);

private:
    std::array<std::uint8_t, 0x800> ram_{};
    Ppu ppu_;
    Cpu6502 cpu_;
    Cartridge cartridge_;
    std::uint8_t controllerState_ = 0;
    std::uint8_t controllerShift_ = 0;
    bool controllerStrobe_ = false;
    bool loaded_ = false;

    void clockPpu(int cycles);
};