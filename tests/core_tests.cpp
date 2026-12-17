#include "cpu6502.hpp"
#include "nes.hpp"
#include "ppu.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

class TestBus final : public CpuBus {
public:
    std::array<std::uint8_t, 65536> memory{};
    std::uint8_t cpuRead(std::uint16_t address) override { return memory[address]; }
    void cpuWrite(std::uint16_t address, std::uint8_t value) override { memory[address] = value; }
};

static std::vector<std::uint8_t> makeRom() {
    std::vector<std::uint8_t> rom(16 + 0x4000, 0);
    std::fill(rom.begin() + 16, rom.end(), 0xea);
    rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1a;
    rom[4] = 1;
    rom[16 + 0x3ffc] = 0x00;
    rom[16 + 0x3ffd] = 0x80;
    rom[16] = 0xa9; // LDA #$00
    rom[17] = 0x00;
    rom[18] = 0xf0; // BEQ +2
    rom[19] = 0x02;
    rom[20] = 0xa9; // skipped LDA #$ff
    rom[21] = 0xff;
    rom[22] = 0xe8; // INX
    rom[23] = 0x4c; // JMP $8016
    rom[24] = 0x16;
    rom[25] = 0x80;
    return rom;
}

static std::vector<std::uint8_t> makeMmc3Rom() {
    std::vector<std::uint8_t> rom(16 + 0x10000 + 0x4000, 0);
    rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1a;
    rom[4] = 4;
    rom[5] = 2;
    rom[6] = 0x40;
    for (std::size_t bank = 0; bank < 8; ++bank)
        std::fill(rom.begin() + 16 + bank * 0x2000, rom.begin() + 16 + (bank + 1) * 0x2000,
            static_cast<std::uint8_t>(bank));
    for (std::size_t bank = 0; bank < 16; ++bank)
        std::fill(rom.begin() + 16 + 0x10000 + bank * 0x400,
            rom.begin() + 16 + 0x10000 + (bank + 1) * 0x400, static_cast<std::uint8_t>(bank));
    const auto lastPrgBank = 16 + 0xfffc;
    rom[lastPrgBank] = 0x00;
    rom[lastPrgBank + 1] = 0x80;
    rom[lastPrgBank + 2] = 0x00;
    rom[lastPrgBank + 3] = 0xc1;
    const auto irqHandler = 16 + 6 * 0x2000 + 0x100;
    rom[irqHandler] = 0xa9;
    rom[irqHandler + 1] = 0x00;
    rom[irqHandler + 2] = 0x8d;
    rom[irqHandler + 3] = 0x00;
    rom[irqHandler + 4] = 0xe0;
    rom[irqHandler + 5] = 0xe6;
    rom[irqHandler + 6] = 0x10;
    rom[irqHandler + 7] = 0x40;
    return rom;
}

static std::uint8_t readPpuMemory(Nes& nes, std::uint16_t address) {
    nes.cpuWrite(0x2006, static_cast<std::uint8_t>(address >> 8));
    nes.cpuWrite(0x2006, static_cast<std::uint8_t>(address));
    nes.cpuRead(0x2007);
    return nes.cpuRead(0x2007);
}

static void writePpuMemory(Ppu& ppu, std::uint16_t address, std::uint8_t value) {
    ppu.cpuWriteRegister(6, static_cast<std::uint8_t>(address >> 8));
    ppu.cpuWriteRegister(6, static_cast<std::uint8_t>(address));
    ppu.cpuWriteRegister(7, value);
}

static void setPpuVramAddress(Ppu& ppu, std::uint16_t address) {
    ppu.cpuWriteRegister(6, static_cast<std::uint8_t>(address >> 8));
    ppu.cpuWriteRegister(6, static_cast<std::uint8_t>(address));
}

static std::uint16_t reverseBits(std::uint16_t value) {
    std::uint16_t reversed = 0;
    for (int bit = 0; bit < 16; ++bit) {
        reversed = static_cast<std::uint16_t>((reversed << 1) | (value & 1));
        value >>= 1;
    }
    return reversed;
}

int main() {
    TestBus bus;
    bus.memory[0xfffc] = 0x00;
    bus.memory[0xfffd] = 0x80;
    bus.memory[0x8000] = 0xa9;
    bus.memory[0x8001] = 0x00;
    bus.memory[0x8002] = 0xf0;
    bus.memory[0x8003] = 0x02;
    bus.memory[0x8004] = 0xa9;
    bus.memory[0x8005] = 0xff;
    bus.memory[0x8006] = 0xe8;
    bus.memory[0x8007] = 0xa9;
    bus.memory[0x8008] = 0x42;
    bus.memory[0x8009] = 0x85;
    bus.memory[0x800a] = 0x10;
    bus.memory[0x800b] = 0x4c;
    bus.memory[0x800c] = 0x06;
    bus.memory[0x800d] = 0x80;
    Cpu6502 cpu(bus);
    cpu.reset();
    cpu.step();
    cpu.step();
    cpu.step();
    assert(cpu.totalCycles() == 7);
    cpu.step();
    cpu.step();
    assert(bus.memory[0x0010] == 0x42);

    TestBus irqBus;
    irqBus.memory[0xfffc] = 0x00;
    irqBus.memory[0xfffd] = 0x80;
    irqBus.memory[0xfffe] = 0x00;
    irqBus.memory[0xffff] = 0x90;
    irqBus.memory[0x8000] = 0x58;
    irqBus.memory[0x9000] = 0xa9;
    irqBus.memory[0x9001] = 0x5a;
    irqBus.memory[0x9002] = 0x85;
    irqBus.memory[0x9003] = 0x10;
    Cpu6502 irqCpu(irqBus);
    irqCpu.reset();
    irqCpu.step();
    irqCpu.setIrqLine(true);
    irqCpu.step();
    irqCpu.step();
    irqCpu.step();
    assert(irqBus.memory[0x0010] == 0x5a);

    TestBus callBus;
    callBus.memory[0xfffc] = 0x00;
    callBus.memory[0xfffd] = 0x80;
    const std::uint8_t callProgram[] = {
        0x20, 0x0a, 0x80, // JSR $800A
        0xa9, 0x55,       // LDA #$55
        0x85, 0x02,       // STA $02
        0x4c, 0x07, 0x80, // JMP $8007
        0xa9, 0x42,       // LDA #$42
        0x60              // RTS
    };
    for (std::size_t index = 0; index < sizeof(callProgram); ++index)
        callBus.memory[0x8000 + index] = callProgram[index];
    Cpu6502 callCpu(callBus);
    callCpu.reset();
    callCpu.step();
    callCpu.step();
    callCpu.step();
    callCpu.step();
    callCpu.step();
    assert(callBus.memory[0x0002] == 0x55);

    auto rom = makeRom();
    Nes nes;
    assert(nes.loadRom(rom.data(), rom.size()));
    assert(nes.hasRom());
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> frame{};
    nes.runFrame(0);
    nes.renderFrame(frame.data());
    assert(frame.front() == 0x632c);
    nes.runFrame(0xa5);
    nes.cpuWrite(0x4016, 1);
    nes.cpuWrite(0x4016, 0);
    for (int bit = 0; bit < 8; ++bit)
        assert((nes.cpuRead(0x4016) & 1) == ((0xa5 >> bit) & 1));
    auto unsupported = rom;
    unsupported[6] = 0x10;
    Nes rejected;
    assert(!rejected.loadRom(unsupported.data(), unsupported.size()));

    auto nes2Rom = rom;
    nes2Rom[7] = 0x08;
    Nes nes2;
    assert(nes2.loadRom(nes2Rom.data(), nes2Rom.size()));

    auto mmc3Rom = makeMmc3Rom();
    Nes mmc3;
    assert(mmc3.loadRom(mmc3Rom.data(), mmc3Rom.size()));
    mmc3.cpuWrite(0x6000, 0x42);
    assert(mmc3.cpuRead(0x6000) == 0x42);
    mmc3.cpuWrite(0xa001, 0xc0);
    mmc3.cpuWrite(0x6000, 0x99);
    assert(mmc3.cpuRead(0x6000) == 0x42);
    mmc3.cpuWrite(0xa001, 0x00);
    assert(mmc3.cpuRead(0x6000) == 0);
    mmc3.cpuWrite(0xa001, 0x80);
    assert(mmc3.cpuRead(0x8000) == 0);
    assert(mmc3.cpuRead(0xa000) == 0);
    assert(mmc3.cpuRead(0xc000) == 6);
    assert(mmc3.cpuRead(0xe000) == 7);
    mmc3.cpuWrite(0x8000, 7);
    mmc3.cpuWrite(0x8001, 4);
    assert(mmc3.cpuRead(0xa000) == 4);
    mmc3.cpuWrite(0x8000, 6);
    mmc3.cpuWrite(0x8001, 3);
    assert(mmc3.cpuRead(0x8000) == 3);
    mmc3.cpuWrite(0x8000, 0x46);
    assert(mmc3.cpuRead(0x8000) == 6);
    assert(mmc3.cpuRead(0xc000) == 3);
    mmc3.cpuWrite(0x8000, 2);
    mmc3.cpuWrite(0x8001, 5);
    assert(readPpuMemory(mmc3, 0x1000) == 5);
    mmc3.cpuWrite(0x8000, 0x82);
    assert(readPpuMemory(mmc3, 0x0000) == 5);

    mmc3Rom[16] = 0x58;
    mmc3Rom[17] = 0xa9;
    mmc3Rom[18] = 0x18;
    mmc3Rom[19] = 0x8d;
    mmc3Rom[20] = 0x01;
    mmc3Rom[21] = 0x20;
    mmc3Rom[22] = 0xa9;
    mmc3Rom[23] = 0x00;
    mmc3Rom[24] = 0x8d;
    mmc3Rom[25] = 0x00;
    mmc3Rom[26] = 0xc0;
    mmc3Rom[27] = 0x8d;
    mmc3Rom[28] = 0x01;
    mmc3Rom[29] = 0xc0;
    mmc3Rom[30] = 0x8d;
    mmc3Rom[31] = 0x01;
    mmc3Rom[32] = 0xe0;
    mmc3Rom[33] = 0x4c;
    mmc3Rom[34] = 0x11;
    mmc3Rom[35] = 0x80;
    Nes irqTest;
    assert(irqTest.loadRom(mmc3Rom.data(), mmc3Rom.size()));
    irqTest.runFrame(0);
    assert(irqTest.cpuRead(0x0010) == 1);

    Ppu ppu;
    ppu.render(frame.data());
    for (const auto pixel : frame) assert(pixel == frame.front());
    ppu.clock(1);
    ppu.cpuWriteRegister(6, 0x3f);
    ppu.cpuWriteRegister(6, 0x00);
    ppu.cpuWriteRegister(7, 0x01);
    ppu.clock(341 * 240);
    ppu.render(frame.data());
    assert(frame[0] == 0x632c);
    assert(frame[Ppu::Width] == 0x0151);
    assert(frame[(Ppu::Height - 1) * Ppu::Width] == 0x0151);
    ppu.cpuWriteRegister(0, 0x80);
    ppu.clock(241 * 341 + 2);
    assert(ppu.consumeNmi());

    Ppu directOutputPpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> directFrame;
    directFrame.fill(0xffff);
    directOutputPpu.setFrameOutput(directFrame.data());
    directOutputPpu.clock(1);
    directOutputPpu.render(directFrame.data());
    assert(directFrame[0] == 0x632c);
    assert(directFrame[Ppu::Width] == 0xffff);
    directFrame.fill(0xffff);
    directOutputPpu.clearFrameReady();
    directOutputPpu.setFrameOutput(directFrame.data());
    directOutputPpu.clock(341 * 262 - 1);
    assert(directOutputPpu.frameReady());
    assert(directFrame[0] == 0xffff);
    directOutputPpu.clearFrameReady();
    directOutputPpu.clock(0);
    assert(directFrame[0] == 0x632c);

    Ppu backgroundCachePpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> backgroundCacheFrame{};
    backgroundCachePpu.setFrameOutput(backgroundCacheFrame.data());
    for (std::uint16_t row = 0; row < 8; ++row) {
        writePpuMemory(backgroundCachePpu, row, row == 0 ? 0x80 : 0x00);
        writePpuMemory(backgroundCachePpu, static_cast<std::uint16_t>(8 + row),
            row == 0 ? 0x40 : 0x00);
    }
    writePpuMemory(backgroundCachePpu, 0x2000, 0);
    writePpuMemory(backgroundCachePpu, 0x23c0, 0);
    writePpuMemory(backgroundCachePpu, 0x3f01, 1);
    writePpuMemory(backgroundCachePpu, 0x3f02, 2);
    setPpuVramAddress(backgroundCachePpu, 0);
    backgroundCachePpu.cpuWriteRegister(1, 0x0a);
    backgroundCachePpu.clock(0);
    assert(backgroundCacheFrame[0] != backgroundCacheFrame[1]);
    assert(backgroundCacheFrame[1] != backgroundCacheFrame[2]);
    writePpuMemory(backgroundCachePpu, 1, 0x00);
    setPpuVramAddress(backgroundCachePpu, 0);
    backgroundCachePpu.clock(341);
    assert(backgroundCacheFrame[Ppu::Width] == backgroundCacheFrame[Ppu::Width + 1]);

    Ppu backgroundLookupPpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> backgroundLookupFrame{};
    backgroundLookupPpu.setFrameOutput(backgroundLookupFrame.data());
    for (std::uint16_t row = 0; row < 8; ++row) {
        writePpuMemory(backgroundLookupPpu, row, row == 0 ? 0x55 : 0x00);
        writePpuMemory(backgroundLookupPpu, static_cast<std::uint16_t>(8 + row), row == 0 ? 0x33 : 0x00);
    }
    writePpuMemory(backgroundLookupPpu, 0x2000, 0);
    writePpuMemory(backgroundLookupPpu, 0x23c0, 0);
    writePpuMemory(backgroundLookupPpu, 0x3f01, 1);
    writePpuMemory(backgroundLookupPpu, 0x3f02, 2);
    writePpuMemory(backgroundLookupPpu, 0x3f03, 3);
    setPpuVramAddress(backgroundLookupPpu, 0);
    backgroundLookupPpu.cpuWriteRegister(1, 0x0a);
    backgroundLookupPpu.clock(0);
    assert(backgroundLookupFrame[0] == backgroundLookupFrame[4]);
    assert(backgroundLookupFrame[1] == backgroundLookupFrame[5]);
    assert(backgroundLookupFrame[2] == backgroundLookupFrame[6]);
    assert(backgroundLookupFrame[3] == backgroundLookupFrame[7]);
    assert(backgroundLookupFrame[0] != backgroundLookupFrame[1]);
    assert(backgroundLookupFrame[1] != backgroundLookupFrame[2]);
    assert(backgroundLookupFrame[2] != backgroundLookupFrame[3]);

    Ppu pioEncodedPpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> pioEncodedFrame{};
    pioEncodedPpu.setFrameOutput(pioEncodedFrame.data());
    pioEncodedPpu.setPioPixelEncoding(true);
    for (std::uint16_t row = 0; row < 8; ++row) {
        writePpuMemory(pioEncodedPpu, row, row == 0 ? 0x55 : 0x00);
        writePpuMemory(pioEncodedPpu, static_cast<std::uint16_t>(8 + row), row == 0 ? 0x33 : 0x00);
    }
    writePpuMemory(pioEncodedPpu, 0x2000, 0);
    writePpuMemory(pioEncodedPpu, 0x23c0, 0);
    writePpuMemory(pioEncodedPpu, 0x3f01, 1);
    writePpuMemory(pioEncodedPpu, 0x3f02, 2);
    writePpuMemory(pioEncodedPpu, 0x3f03, 3);
    setPpuVramAddress(pioEncodedPpu, 0);
    pioEncodedPpu.cpuWriteRegister(1, 0x0a);
    pioEncodedPpu.clock(0);
    for (int pixel = 0; pixel < 8; ++pixel)
        assert(pioEncodedFrame[pixel] == reverseBits(backgroundLookupFrame[pixel]));

    std::array<std::uint8_t, 0x4000> bankedChr{};
    bankedChr[0] = 0x80;
    bankedChr[8 * 0x400 + 8] = 0x80;
    const auto renderBankedPixel = [&bankedChr](std::uint16_t bank) {
        Ppu bankedPpu;
        std::array<std::uint16_t, Ppu::Width * Ppu::Height> bankedFrame{};
        bankedPpu.loadChr(bankedChr.data(), bankedChr.size(), false);
        bankedPpu.setFrameOutput(bankedFrame.data());
        std::array<std::uint16_t, 8> banks{};
        banks[0] = bank;
        bankedPpu.setChrBanks(banks);
        writePpuMemory(bankedPpu, 0x2000, 0);
        writePpuMemory(bankedPpu, 0x23c0, 0);
        writePpuMemory(bankedPpu, 0x3f01, 1);
        writePpuMemory(bankedPpu, 0x3f02, 2);
        setPpuVramAddress(bankedPpu, 0);
        bankedPpu.cpuWriteRegister(1, 0x0a);
        bankedPpu.clock(0);
        return bankedFrame[0];
    };
    assert(renderBankedPixel(0) != renderBankedPixel(8));

    Ppu spritePpu;
    const auto writePpuMemory = [&spritePpu](std::uint16_t address, std::uint8_t value) {
        spritePpu.cpuWriteRegister(6, static_cast<std::uint8_t>(address >> 8));
        spritePpu.cpuWriteRegister(6, static_cast<std::uint8_t>(address));
        spritePpu.cpuWriteRegister(7, value);
    };
    for (std::uint16_t row = 0; row < 8; ++row) writePpuMemory(row, 0xff);
    writePpuMemory(0x3f01, 0x01);
    writePpuMemory(0x3f11, 0x02);
    writePpuMemory(0x3f15, 0x03);
    spritePpu.cpuWriteRegister(3, 0);
    for (int sprite = 0; sprite < 9; ++sprite) {
        spritePpu.cpuWriteRegister(4, 0);
        spritePpu.cpuWriteRegister(4, 0);
        spritePpu.cpuWriteRegister(4, sprite == 0 ? 0x20 : 0);
        spritePpu.cpuWriteRegister(4, sprite < 2 ? 10 : sprite == 8 ? 120 : 90);
    }
    spritePpu.cpuWriteRegister(1, 0x1e);
    spritePpu.clock(1);
    spritePpu.clock(340);
    spritePpu.render(frame.data());
    assert(frame[Ppu::Width + 10] == frame[Ppu::Width + 11]);
    assert(frame[Ppu::Width + 120] == frame[Ppu::Width + 130]);
    assert((spritePpu.cpuReadRegister(2) & 0x20) != 0);

    Ppu pioSpritePpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> pioSpriteFrame{};
    pioSpritePpu.setFrameOutput(pioSpriteFrame.data());
    pioSpritePpu.setPioPixelEncoding(true);
    for (std::uint16_t row = 0; row < 8; ++row) ::writePpuMemory(pioSpritePpu, row, 0xff);
    ::writePpuMemory(pioSpritePpu, 0x3f01, 0x01);
    ::writePpuMemory(pioSpritePpu, 0x3f11, 0x02);
    ::writePpuMemory(pioSpritePpu, 0x3f15, 0x03);
    pioSpritePpu.cpuWriteRegister(3, 0);
    for (int sprite = 0; sprite < 9; ++sprite) {
        pioSpritePpu.cpuWriteRegister(4, 0);
        pioSpritePpu.cpuWriteRegister(4, 0);
        pioSpritePpu.cpuWriteRegister(4, sprite == 0 ? 0x20 : 0);
        pioSpritePpu.cpuWriteRegister(4, sprite < 2 ? 10 : sprite == 8 ? 120 : 90);
    }
    pioSpritePpu.cpuWriteRegister(1, 0x1e);
    pioSpritePpu.clock(1);
    pioSpritePpu.clock(340);
    pioSpritePpu.render(pioSpriteFrame.data());
    for (std::size_t pixel = 0; pixel < pioSpriteFrame.size(); ++pixel)
        assert(pioSpriteFrame[pixel] == reverseBits(frame[pixel]));

    const auto renderPriorityScene = [](Ppu& priorityPpu, std::uint16_t* priorityFrame,
                                        bool includeSprite, bool behindBackground) {
        priorityPpu.setFrameOutput(priorityFrame);
        for (std::uint16_t row = 0; row < 8; ++row) {
            ::writePpuMemory(priorityPpu, row, row == 0 ? 0x0f : 0x00);
            ::writePpuMemory(priorityPpu, static_cast<std::uint16_t>(8 + row), 0x00);
            ::writePpuMemory(priorityPpu, static_cast<std::uint16_t>(16 + row), 0xff);
            ::writePpuMemory(priorityPpu, static_cast<std::uint16_t>(24 + row), 0x00);
        }
        ::writePpuMemory(priorityPpu, 0x2000, 0);
        ::writePpuMemory(priorityPpu, 0x23c0, 0);
        ::writePpuMemory(priorityPpu, 0x3f01, 1);
        ::writePpuMemory(priorityPpu, 0x3f11, 2);
        if (includeSprite) {
            priorityPpu.cpuWriteRegister(3, 0);
            priorityPpu.cpuWriteRegister(4, 0xff);
            priorityPpu.cpuWriteRegister(4, 1);
            priorityPpu.cpuWriteRegister(4, behindBackground ? 0x20 : 0);
            priorityPpu.cpuWriteRegister(4, 60);
        }
        setPpuVramAddress(priorityPpu, 0);
        priorityPpu.cpuWriteRegister(1, includeSprite ? 0x1e : 0x0a);
        priorityPpu.clock(0);
    };
    Ppu backgroundPriorityPpu;
    Ppu behindPriorityPpu;
    Ppu frontPriorityPpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> backgroundPriorityFrame{};
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> behindPriorityFrame{};
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> frontPriorityFrame{};
    renderPriorityScene(backgroundPriorityPpu, backgroundPriorityFrame.data(), false, false);
    renderPriorityScene(behindPriorityPpu, behindPriorityFrame.data(), true, true);
    renderPriorityScene(frontPriorityPpu, frontPriorityFrame.data(), true, false);
    for (int x = 60; x < 64; ++x) {
        assert(behindPriorityFrame[x] == backgroundPriorityFrame[x]);
        assert(frontPriorityFrame[x] != backgroundPriorityFrame[x]);
    }
    for (int x = 64; x < 68; ++x) {
        assert(behindPriorityFrame[x] == frontPriorityFrame[x]);
        assert(behindPriorityFrame[x] != backgroundPriorityFrame[x]);
    }

    Ppu wrappedSpritePpu;
    const auto writeWrappedSpritePpu = [&wrappedSpritePpu](std::uint16_t address, std::uint8_t value) {
        wrappedSpritePpu.cpuWriteRegister(6, static_cast<std::uint8_t>(address >> 8));
        wrappedSpritePpu.cpuWriteRegister(6, static_cast<std::uint8_t>(address));
        wrappedSpritePpu.cpuWriteRegister(7, value);
    };
    for (std::uint16_t row = 0; row < 8; ++row) writeWrappedSpritePpu(row, 0xff);
    writeWrappedSpritePpu(0x3f11, 0x02);
    wrappedSpritePpu.cpuWriteRegister(3, 0);
    wrappedSpritePpu.cpuWriteRegister(4, 0xff);
    wrappedSpritePpu.cpuWriteRegister(4, 0);
    wrappedSpritePpu.cpuWriteRegister(4, 0);
    wrappedSpritePpu.cpuWriteRegister(4, 30);
    wrappedSpritePpu.cpuWriteRegister(1, 0x14);
    wrappedSpritePpu.clock(1);
    wrappedSpritePpu.render(frame.data());
    assert(frame[30] != frame[0]);

    Ppu movedSpritePpu;
    std::array<std::uint16_t, Ppu::Width * Ppu::Height> movedSpriteFrame{};
    movedSpritePpu.setFrameOutput(movedSpriteFrame.data());
    for (std::uint16_t row = 0; row < 8; ++row)
        ::writePpuMemory(movedSpritePpu, row, 0xff);
    ::writePpuMemory(movedSpritePpu, 0x3f11, 0x02);
    movedSpritePpu.cpuWriteRegister(3, 0);
    movedSpritePpu.cpuWriteRegister(4, 0);
    movedSpritePpu.cpuWriteRegister(4, 0);
    movedSpritePpu.cpuWriteRegister(4, 0);
    movedSpritePpu.cpuWriteRegister(4, 40);
    movedSpritePpu.cpuWriteRegister(1, 0x14);
    movedSpritePpu.clock(0);
    movedSpritePpu.cpuWriteRegister(3, 0);
    movedSpritePpu.cpuWriteRegister(4, 1);
    movedSpritePpu.clock(341);
    assert(movedSpriteFrame[Ppu::Width + 40] == movedSpriteFrame[Ppu::Width + 39]);
    movedSpritePpu.clock(341);
    assert(movedSpriteFrame[2 * Ppu::Width + 40] != movedSpriteFrame[2 * Ppu::Width + 39]);
    return 0;
}