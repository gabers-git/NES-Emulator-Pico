#pragma once

#include <cstdint>

class CpuBus {
public:
    virtual ~CpuBus() = default;
    virtual std::uint8_t cpuRead(std::uint16_t address) = 0;
    virtual void cpuWrite(std::uint16_t address, std::uint8_t value) = 0;
};

class Nes;

class Cpu6502 {
public:
    explicit Cpu6502(CpuBus& bus);
    void reset();
    std::uint8_t step();
    std::uint8_t nmi();
    void setIrqLine(bool asserted);
    std::uint64_t totalCycles() const;

private:
    friend class Nes;

    enum Flag : std::uint8_t {
        Carry = 1 << 0,
        Zero = 1 << 1,
        InterruptDisable = 1 << 2,
        Decimal = 1 << 3,
        Break = 1 << 4,
        Unused = 1 << 5,
        Overflow = 1 << 6,
        Negative = 1 << 7
    };

    CpuBus& bus_;
    Nes* nes_ = nullptr;

    std::uint8_t a_ = 0;
    std::uint8_t x_ = 0;
    std::uint8_t y_ = 0;
    std::uint8_t sp_ = 0xfd;
    std::uint8_t status_ = InterruptDisable | Unused;
    std::uint16_t pc_ = 0;
    std::uint64_t totalCycles_ = 0;
    bool irqLine_ = false;

    std::uint8_t fetch();
    std::uint16_t address(std::uint8_t mode, bool& pageCrossed);
    void push(std::uint8_t value);
    std::uint8_t pop();
    void setFlag(Flag flag, bool value);
    bool flag(Flag flag) const;
    void setZeroNegative(std::uint8_t value);
    void adc(std::uint8_t value);
    void compare(std::uint8_t left, std::uint8_t right);
    void branch(bool condition, std::uint8_t& cycles, std::int8_t displacement);
    std::uint8_t readMemory(std::uint16_t address);
    void writeMemory(std::uint16_t address, std::uint8_t value);
};