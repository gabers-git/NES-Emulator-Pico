#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

enum class MirroringMode : std::uint8_t {
    Horizontal,
    Vertical,
    OneScreenLow,
    OneScreenHigh,
    FourScreen,
};

struct RomImage {
    const std::uint8_t* prgRom = nullptr;
    std::size_t prgSize = 0;
    const std::uint8_t* chrRom = nullptr;
    std::size_t chrSize = 0;
    std::uint16_t mapperId = 0;
    std::uint8_t submapperId = 0;
    bool nes2 = false;
    bool battery = false;
    bool chrWritable = false;
    bool trainer = false;
    bool fourScreen = false;
    MirroringMode mirroring = MirroringMode::Horizontal;
};

class Mapper {
public:
    virtual ~Mapper() = default;
    virtual void reset() {}
    virtual std::uint8_t cpuRead(std::uint16_t address) = 0;
    virtual void cpuWrite(std::uint16_t address, std::uint8_t value) = 0;
    virtual std::uint8_t ppuRead(std::uint16_t address) = 0;
    virtual void ppuWrite(std::uint16_t address, std::uint8_t value) = 0;
    virtual void ppuAddressChanged(std::uint16_t address);
    virtual void cpuCycle() {}
    virtual bool irqPending() const { return false; }
    virtual MirroringMode mirroring() const = 0;
};

class Cartridge {
public:
    bool load(const std::uint8_t* data, std::size_t size);
    bool hasRom() const;
    void reset();

    std::uint8_t cpuRead(std::uint16_t address);
    void cpuWrite(std::uint16_t address, std::uint8_t value);
    std::uint8_t ppuRead(std::uint16_t address);
    void ppuWrite(std::uint16_t address, std::uint8_t value);
    void ppuAddressChanged(std::uint16_t address);

    std::uint16_t mapperId() const;
    std::uint8_t submapperId() const;
    MirroringMode mirroring() const;
    bool irqPending() const;
    const std::array<std::uint16_t, 8>& chrBanks() const;
    bool chrBanksChanged() const;
    void clearChrBanksChanged();

private:
    RomImage image_{};
    std::array<std::uint8_t, 0x2000> prgRam_{};
    std::array<std::uint8_t, 0x2000> chrRam_{};
    std::array<std::uint16_t, 4> prgBanks_{};
    std::array<std::uint16_t, 8> chrBanks_{};
    std::unique_ptr<Mapper> mapper_;
    bool loaded_ = false;
    bool chrBanksChanged_ = false;

    friend class NromMapper;
    friend class Mmc3Mapper;
};

class NromMapper final : public Mapper {
public:
    explicit NromMapper(Cartridge& cartridge);
    std::uint8_t cpuRead(std::uint16_t address) override;
    void cpuWrite(std::uint16_t address, std::uint8_t value) override;
    std::uint8_t ppuRead(std::uint16_t address) override;
    void ppuWrite(std::uint16_t address, std::uint8_t value) override;
    MirroringMode mirroring() const override;

private:
    Cartridge& cartridge_;
};

class Mmc3Mapper final : public Mapper {
public:
    explicit Mmc3Mapper(Cartridge& cartridge);
    void reset() override;
    std::uint8_t cpuRead(std::uint16_t address) override;
    void cpuWrite(std::uint16_t address, std::uint8_t value) override;
    std::uint8_t ppuRead(std::uint16_t address) override;
    void ppuWrite(std::uint16_t address, std::uint8_t value) override;
    void ppuAddressChanged(std::uint16_t address) override;
    bool irqPending() const override;
    MirroringMode mirroring() const override;

private:
    Cartridge& cartridge_;
    std::array<std::uint8_t, 8> registers_{};
    std::uint8_t bankSelect_ = 0;
    std::uint8_t irqLatch_ = 0;
    std::uint8_t irqCounter_ = 0;
    bool irqReload_ = false;
    bool irqEnabled_ = false;
    bool ramEnabled_ = true;
    bool ramWriteProtected_ = false;
    bool a12High_ = false;

    void updateBanks();
};
