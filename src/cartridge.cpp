#include "cartridge.hpp"

#include <algorithm>
#include <cstring>

namespace {
std::size_t nes2Size(std::uint8_t encoded, std::size_t unit) {
    if ((encoded & 0x0f) != 0x0f)
        return static_cast<std::size_t>(encoded) * unit;

    const unsigned exponent = encoded >> 2;
    const unsigned multiplier = ((encoded & 3) * 2) + 1;
    std::uint64_t units = static_cast<std::uint64_t>(multiplier) << exponent;
    if (units > (UINT64_MAX / unit)) return 0;
    return static_cast<std::size_t>(units * unit);
}
}

void Mapper::ppuAddressChanged(std::uint16_t) {}

bool Cartridge::load(const std::uint8_t* data, std::size_t size) {
    if (!data || size < 16 || std::memcmp(data, "NES\x1a", 4) != 0)
        return false;

    const bool nes2 = (data[7] & 0x0c) == 0x08;
    const std::uint16_t mapper = static_cast<std::uint16_t>((data[6] >> 4) | (data[7] & 0xf0) |
        (nes2 ? ((data[8] & 0x0f) << 8) : 0));
    if (nes2) {
        if ((data[7] & 0x03) != 0) return false;
    }

    std::size_t prgBytes;
    std::size_t chrBytes;
    if (nes2) {
        prgBytes = nes2Size(data[4], 0x4000);
        chrBytes = nes2Size(data[5], 0x2000);
    } else {
        prgBytes = static_cast<std::size_t>(data[4]) * 0x4000;
        chrBytes = static_cast<std::size_t>(data[5]) * 0x2000;
    }
    if (prgBytes == 0) return false;

    const std::size_t trainerSize = (data[6] & 0x04) ? 512 : 0;
    const std::size_t dataOffset = 16 + trainerSize;
    if (size < dataOffset + prgBytes || size - dataOffset - prgBytes < chrBytes)
        return false;

    image_ = {};
    image_.prgRom = data + dataOffset;
    image_.prgSize = prgBytes;
    image_.chrRom = chrBytes ? data + dataOffset + prgBytes : nullptr;
    image_.chrSize = chrBytes;
    image_.mapperId = mapper;
    image_.submapperId = nes2 ? static_cast<std::uint8_t>(data[8] >> 4) : 0;
    image_.nes2 = nes2;
    image_.battery = (data[6] & 0x02) != 0;
    image_.chrWritable = chrBytes == 0;
    image_.trainer = trainerSize != 0;
    image_.fourScreen = (data[6] & 0x08) != 0;
    if (image_.fourScreen) image_.mirroring = MirroringMode::FourScreen;
    else image_.mirroring = (data[6] & 1) ? MirroringMode::Vertical : MirroringMode::Horizontal;

    prgRam_.fill(0);
    chrRam_.fill(0);
    prgBanks_.fill(0);
    chrBanks_.fill(0);

    if (mapper == 0) mapper_ = std::unique_ptr<Mapper>(new NromMapper(*this));
    else if (mapper == 4) mapper_ = std::unique_ptr<Mapper>(new Mmc3Mapper(*this));
    else {
        mapper_.reset();
        loaded_ = false;
        return false;
    }

    loaded_ = true;
    reset();
    return true;
}

bool Cartridge::hasRom() const { return loaded_; }

void Cartridge::reset() {
    prgRam_.fill(0);
    if (image_.chrWritable) chrRam_.fill(0);
    chrBanks_.fill(0);
    chrBanksChanged_ = true;
    if (mapper_) mapper_->reset();
}

std::uint8_t Cartridge::cpuRead(std::uint16_t address) {
    if (!loaded_ || !mapper_) return 0;
    return mapper_->cpuRead(address);
}

void Cartridge::cpuWrite(std::uint16_t address, std::uint8_t value) {
    if (loaded_ && mapper_) mapper_->cpuWrite(address, value);
}

std::uint8_t Cartridge::ppuRead(std::uint16_t address) {
    if (!loaded_ || !mapper_) return 0;
    return mapper_->ppuRead(address);
}

void Cartridge::ppuWrite(std::uint16_t address, std::uint8_t value) {
    if (loaded_ && mapper_) mapper_->ppuWrite(address, value);
}

void Cartridge::ppuAddressChanged(std::uint16_t address) {
    if (mapper_) mapper_->ppuAddressChanged(address);
}

std::uint16_t Cartridge::mapperId() const { return image_.mapperId; }
std::uint8_t Cartridge::submapperId() const { return image_.submapperId; }
MirroringMode Cartridge::mirroring() const { return mapper_ ? mapper_->mirroring() : image_.mirroring; }
bool Cartridge::irqPending() const { return mapper_ ? mapper_->irqPending() : false; }
const std::array<std::uint16_t, 8>& Cartridge::chrBanks() const { return chrBanks_; }
bool Cartridge::chrBanksChanged() const { return chrBanksChanged_; }
void Cartridge::clearChrBanksChanged() { chrBanksChanged_ = false; }

NromMapper::NromMapper(Cartridge& cartridge) : cartridge_(cartridge) {
    const std::size_t bankCount = cartridge.image_.prgSize / 0x4000;
    const std::size_t prgBanks = cartridge.image_.prgSize / 0x2000;
    cartridge.prgBanks_[0] = 0;
    cartridge.prgBanks_[1] = static_cast<std::uint16_t>(bankCount == 1 ? 0 : 1);

    if (prgBanks == 2) {
        cartridge.prgBanks_[0] = 0;
        cartridge.prgBanks_[1] = 1;
    } else if (prgBanks == 1) {
        cartridge.prgBanks_[0] = cartridge.prgBanks_[1] = 0;
    }

    const std::size_t chrBankCount = cartridge.image_.chrSize / 0x400;
    for (std::size_t slot = 0; slot < cartridge.chrBanks_.size(); ++slot)
        cartridge.chrBanks_[slot] = static_cast<std::uint16_t>(chrBankCount
            ? slot % chrBankCount : slot % 8);
    cartridge.chrBanksChanged_ = true;
}

std::uint8_t NromMapper::cpuRead(std::uint16_t address) {
    if (address >= 0x6000 && address < 0x8000)
        return cartridge_.prgRam_[address - 0x6000];
    if (address >= 0x8000) {
        const std::size_t bankCount = cartridge_.image_.prgSize / 0x2000;
        const std::size_t relative = (address - 0x8000) / 0x2000;
        std::size_t bank = (relative == 0) ? cartridge_.prgBanks_[0] : cartridge_.prgBanks_[1];
        if (bankCount) bank %= bankCount;
        const std::size_t offset = bank * 0x2000 + (address & 0x1fff);
        return cartridge_.image_.prgRom[offset];
    }
    return 0;
}

void NromMapper::cpuWrite(std::uint16_t address, std::uint8_t value) {
    if (address >= 0x6000 && address < 0x8000)
        cartridge_.prgRam_[address - 0x6000] = value;
}

std::uint8_t NromMapper::ppuRead(std::uint16_t address) {
    address &= 0x1fff;
    const std::size_t slot = address / 0x400;
    const std::size_t offset = cartridge_.chrBanks_[slot] * 0x400 + (address & 0x3ff);
    if (!cartridge_.image_.chrWritable)
        return cartridge_.image_.chrRom[offset % cartridge_.image_.chrSize];
    return cartridge_.chrRam_[offset];
}

void NromMapper::ppuWrite(std::uint16_t address, std::uint8_t value) {
    if (!cartridge_.image_.chrWritable) return;
    address &= 0x1fff;
    const std::size_t slot = address / 0x400;
    const std::size_t offset = cartridge_.chrBanks_[slot] * 0x400 + (address & 0x3ff);
    cartridge_.chrRam_[offset] = value;
}

MirroringMode NromMapper::mirroring() const { return cartridge_.image_.mirroring; }

Mmc3Mapper::Mmc3Mapper(Cartridge& cartridge) : cartridge_(cartridge) { reset(); }

void Mmc3Mapper::reset() {
    registers_.fill(0);
    bankSelect_ = 0;
    irqLatch_ = irqCounter_ = 0;
    irqReload_ = irqEnabled_ = false;
    ramEnabled_ = true;
    ramWriteProtected_ = false;
    a12High_ = false;
    updateBanks();
}

std::uint8_t Mmc3Mapper::cpuRead(std::uint16_t address) {
    if (address >= 0x6000 && address < 0x8000)
        return ramEnabled_ ? cartridge_.prgRam_[address - 0x6000] : 0;
    if (address >= 0x8000) {
        const std::size_t slot = (address - 0x8000) / 0x2000;
        const std::size_t bankCount = cartridge_.image_.prgSize / 0x2000;
        const std::size_t bank = cartridge_.prgBanks_[slot] % bankCount;
        const std::size_t offset = bank * 0x2000 + (address & 0x1fff);
        return cartridge_.image_.prgRom[offset];
    }
    return 0;
}

void Mmc3Mapper::cpuWrite(std::uint16_t address, std::uint8_t value) {
    if (address >= 0x6000 && address < 0x8000) {
        if (ramEnabled_ && !ramWriteProtected_) cartridge_.prgRam_[address - 0x6000] = value;
        return;
    }
    if (address < 0x8000) return;

    switch (address & 0xe001) {
    case 0x8000:
        bankSelect_ = value;
        updateBanks();
        break;
    case 0x8001:
        registers_[bankSelect_ & 7] = value;
        updateBanks();
        break;
    case 0xa000:
        if (!cartridge_.image_.fourScreen)
            cartridge_.image_.mirroring = (value & 1) ? MirroringMode::Horizontal : MirroringMode::Vertical;
        break;
    case 0xa001:
        ramEnabled_ = (value & 0x80) != 0;
        ramWriteProtected_ = (value & 0x40) != 0;
        break;
    case 0xc000:
        irqLatch_ = value;
        break;
    case 0xc001:
        irqReload_ = true;
        break;
    case 0xe000:
        irqEnabled_ = false;
        break;
    case 0xe001:
        irqEnabled_ = true;
        break;
    }
}

std::uint8_t Mmc3Mapper::ppuRead(std::uint16_t address) {
    address &= 0x1fff;
    const std::size_t slot = address / 0x400;
    const std::size_t bankCount = cartridge_.image_.chrSize / 0x400;
    const std::size_t bank = cartridge_.chrBanks_[slot] % (bankCount ? bankCount : 8);
    const std::size_t offset = bank * 0x400 + (address & 0x3ff);
    if (!cartridge_.image_.chrWritable)
        return cartridge_.image_.chrRom[offset];
    return cartridge_.chrRam_[offset];
}

void Mmc3Mapper::ppuWrite(std::uint16_t address, std::uint8_t value) {
    if (!cartridge_.image_.chrWritable) return;
    address &= 0x1fff;
    const std::size_t slot = address / 0x400;
    const std::size_t offset = cartridge_.chrBanks_[slot] * 0x400 + (address & 0x3ff);
    cartridge_.chrRam_[offset] = value;
}

void Mmc3Mapper::ppuAddressChanged(std::uint16_t address) {
    const bool high = (address & 0x1000) != 0;
    if (high && !a12High_) {
        if (irqReload_ || irqCounter_ == 0) {
            irqCounter_ = irqLatch_;
            irqReload_ = false;
        } else {
            --irqCounter_;
        }
    }
    a12High_ = high;
}

bool Mmc3Mapper::irqPending() const { return irqEnabled_ && irqCounter_ == 0; }
MirroringMode Mmc3Mapper::mirroring() const { return cartridge_.image_.mirroring; }

void Mmc3Mapper::updateBanks() {
    const std::size_t prgBankCount = cartridge_.image_.prgSize / 0x2000;
    if (prgBankCount >= 2) {
        const std::size_t last = prgBankCount - 1;
        const std::size_t secondLast = prgBankCount - 2;
        const std::size_t bank6 = registers_[6] % prgBankCount;
        const std::size_t bank7 = registers_[7] % prgBankCount;
        if (bankSelect_ & 0x40)
            cartridge_.prgBanks_ = {static_cast<std::uint16_t>(secondLast), static_cast<std::uint16_t>(bank7),
                static_cast<std::uint16_t>(bank6), static_cast<std::uint16_t>(last)};
        else
            cartridge_.prgBanks_ = {static_cast<std::uint16_t>(bank6), static_cast<std::uint16_t>(bank7),
                static_cast<std::uint16_t>(secondLast), static_cast<std::uint16_t>(last)};
    }

    std::array<std::uint16_t, 8> banks{};
    const std::uint16_t bank0 = static_cast<std::uint16_t>(registers_[0] & 0xfe);
    const std::uint16_t bank1 = static_cast<std::uint16_t>(registers_[1] & 0xfe);
    if (bankSelect_ & 0x80)
        banks = {registers_[2], registers_[3], registers_[4], registers_[5], bank0,
            static_cast<std::uint16_t>(bank0 + 1), bank1, static_cast<std::uint16_t>(bank1 + 1)};
    else
        banks = {bank0, static_cast<std::uint16_t>(bank0 + 1), bank1,
            static_cast<std::uint16_t>(bank1 + 1), registers_[2], registers_[3],
            registers_[4], registers_[5]};
    cartridge_.chrBanks_ = banks;
    cartridge_.chrBanksChanged_ = true;
}
