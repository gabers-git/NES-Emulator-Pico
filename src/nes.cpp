#include "nes.hpp"

#include <algorithm>

Nes::Nes() : cpu_(*this) { cpu_.nes_ = this; }

bool Nes::loadRom(const std::uint8_t* data, std::size_t size) {
    if (!cartridge_.load(data, size)) {
        loaded_ = false;
        return false;
    }

    ppu_.reset();
    ppu_.setCartridge(&cartridge_);
    ppu_.setMirroring(cartridge_.mirroring() == MirroringMode::Vertical);
    ppu_.loadChr(nullptr, 0, true);
    loaded_ = true;
    reset();
    return true;
}

bool Nes::hasRom() const { return loaded_; }

void Nes::reset() {
    ram_.fill(0);
    controllerState_ = controllerShift_ = 0;
    controllerStrobe_ = false;
    cartridge_.reset();
    cpu_.setIrqLine(false);
    cpu_.reset();
}

void Nes::setFrameOutput(std::uint16_t* output) { ppu_.setFrameOutput(output); }
void Nes::setPioPixelEncoding(bool enabled) { ppu_.setPioPixelEncoding(enabled); }
void Nes::enableAsyncRendering() { ppu_.enableAsyncRendering(); }

void Nes::runFrame(std::uint8_t buttons) {
    if (!loaded_) return;
    controllerState_ = buttons;
    if (controllerStrobe_) controllerShift_ = controllerState_;
    ppu_.clearFrameReady();
    ppu_.clock(0);
    while (!ppu_.frameReady()) {
        const auto cycles = cpu_.step();
        clockPpu(cycles * 3);
        if (ppu_.consumeNmi()) clockPpu(cpu_.nmi() * 3);
    }
}

void Nes::renderFrame(std::uint16_t* output) { ppu_.render(output); }
std::uint32_t Nes::takePpuRenderTimeUs() { return ppu_.takeRenderTimeUs(); }

std::uint8_t Nes::cpuReadFast(std::uint16_t address) {
    if (address < 0x2000) return ram_[address & 0x07ff];
    if (address >= 0x6000) return cartridge_.cpuRead(address);
    return cpuRead(address);
}

void Nes::cpuWriteFast(std::uint16_t address, std::uint8_t value) {
    if (address < 0x2000) ram_[address & 0x07ff] = value;
    else if (address >= 0x6000) cartridge_.cpuWrite(address, value);
    else cpuWrite(address, value);
}

std::uint8_t Nes::cpuRead(std::uint16_t address) {
    if (address < 0x2000) return ram_[address & 0x07ff];
    if (address < 0x4000) return ppu_.cpuReadRegister(address);
    if (address == 0x4016 || address == 0x4017) {
        if (address == 0x4017) return 0x40;
        const auto bit = controllerStrobe_ ? (controllerState_ & 1) : (controllerShift_ & 1);
        if (!controllerStrobe_) controllerShift_ = static_cast<std::uint8_t>((controllerShift_ >> 1) | 0x80);
        return static_cast<std::uint8_t>(0x40 | bit);
    }
    if (address >= 0x6000) return cartridge_.cpuRead(address);
    return 0;
}

void Nes::cpuWrite(std::uint16_t address, std::uint8_t value) {
    if (address < 0x2000) {
        ram_[address & 0x07ff] = value;
    } else if (address < 0x4000) {
        ppu_.cpuWriteRegister(address, value);
    } else if (address == 0x4014) {
        const auto source = static_cast<std::uint16_t>(value << 8);
        for (std::uint16_t offset = 0; offset < 256; ++offset)
            ppu_.dmaWrite(cpuRead(static_cast<std::uint16_t>(source + offset)));
    } else if (address == 0x4016) {
        const bool nextStrobe = (value & 1) != 0;
        if (nextStrobe || controllerStrobe_) controllerShift_ = controllerState_;
        controllerStrobe_ = nextStrobe;
    } else if (address >= 0x6000) {
        cartridge_.cpuWrite(address, value);
    }
}

void Nes::clockPpu(int cycles) {
    ppu_.clock(cycles);
    cpu_.setIrqLine(cartridge_.irqPending());
}