#include "cpu6502.hpp"
#include "nes.hpp"

#include <array>
#include <initializer_list>

namespace {
enum class Op : std::uint8_t {
    Invalid, Ora, And, Eor, Adc, Sta, Lda, Cmp, Sbc, Asl, Rol, Lsr, Ror,
    Stx, Ldx, Dec, Inc, Sty, Ldy, Cpy, Cpx, Bit, Brk, Jmp, Jsr, Rti, Rts,
    Bcc, Bcs, Beq, Bmi, Bne, Bpl, Bvc, Bvs, Clc, Cld, Cli, Clv, Sec, Sed,
    Sei, Tax, Tay, Tsx, Txa, Txs, Tya, Dex, Dey, Inx, Iny, Pha, Php, Pla,
    Plp, Nop
};

enum Mode : std::uint8_t { Implied, Accumulator, Immediate, ZeroPage, ZeroPageX,
    ZeroPageY, Absolute, AbsoluteX, AbsoluteY, Indirect, IndexedIndirect,
    IndirectIndexed, Relative };

struct Instruction {
    Op op = Op::Invalid;
    Mode mode = Implied;
    std::uint8_t cycles = 2;
    bool readsOperand = false;
};

constexpr auto InstructionTable = [] {
        std::array<Instruction, 256> result{};
        const auto set = [&result](Op op, Mode mode, std::uint8_t cycles,
                                   std::initializer_list<std::uint8_t> codes) {
            const bool readsOperand = mode != Implied && mode != Accumulator &&
                op != Op::Invalid && op != Op::Sta && op != Op::Stx && op != Op::Sty &&
                op != Op::Jmp && op != Op::Jsr && op != Op::Brk && op != Op::Rti &&
                op != Op::Rts && op != Op::Bcc && op != Op::Bcs && op != Op::Beq &&
                op != Op::Bmi && op != Op::Bne && op != Op::Bpl && op != Op::Bvc &&
                op != Op::Bvs;
            for (const auto code : codes) result[code] = {op, mode, cycles, readsOperand};
        };

        set(Op::Ora, IndexedIndirect, 6, {0x01}); set(Op::Ora, ZeroPage, 3, {0x05});
        set(Op::Ora, Immediate, 2, {0x09}); set(Op::Ora, Absolute, 4, {0x0d});
        set(Op::Ora, IndirectIndexed, 5, {0x11}); set(Op::Ora, ZeroPageX, 4, {0x15});
        set(Op::Ora, AbsoluteY, 4, {0x19}); set(Op::Ora, AbsoluteX, 4, {0x1d});
        set(Op::And, IndexedIndirect, 6, {0x21}); set(Op::And, ZeroPage, 3, {0x25});
        set(Op::And, Immediate, 2, {0x29}); set(Op::And, Absolute, 4, {0x2d});
        set(Op::And, IndirectIndexed, 5, {0x31}); set(Op::And, ZeroPageX, 4, {0x35});
        set(Op::And, AbsoluteY, 4, {0x39}); set(Op::And, AbsoluteX, 4, {0x3d});
        set(Op::Eor, IndexedIndirect, 6, {0x41}); set(Op::Eor, ZeroPage, 3, {0x45});
        set(Op::Eor, Immediate, 2, {0x49}); set(Op::Eor, Absolute, 4, {0x4d});
        set(Op::Eor, IndirectIndexed, 5, {0x51}); set(Op::Eor, ZeroPageX, 4, {0x55});
        set(Op::Eor, AbsoluteY, 4, {0x59}); set(Op::Eor, AbsoluteX, 4, {0x5d});
        set(Op::Adc, IndexedIndirect, 6, {0x61}); set(Op::Adc, ZeroPage, 3, {0x65});
        set(Op::Adc, Immediate, 2, {0x69}); set(Op::Adc, Absolute, 4, {0x6d});
        set(Op::Adc, IndirectIndexed, 5, {0x71}); set(Op::Adc, ZeroPageX, 4, {0x75});
        set(Op::Adc, AbsoluteY, 4, {0x79}); set(Op::Adc, AbsoluteX, 4, {0x7d});
        set(Op::Sta, IndexedIndirect, 6, {0x81}); set(Op::Sta, ZeroPage, 3, {0x85});
        set(Op::Sta, Absolute, 4, {0x8d}); set(Op::Sta, IndirectIndexed, 6, {0x91});
        set(Op::Sta, ZeroPageX, 4, {0x95}); set(Op::Sta, AbsoluteY, 5, {0x99});
        set(Op::Sta, AbsoluteX, 5, {0x9d});
        set(Op::Lda, IndexedIndirect, 6, {0xa1}); set(Op::Lda, ZeroPage, 3, {0xa5});
        set(Op::Lda, Immediate, 2, {0xa9}); set(Op::Lda, Absolute, 4, {0xad});
        set(Op::Lda, IndirectIndexed, 5, {0xb1}); set(Op::Lda, ZeroPageX, 4, {0xb5});
        set(Op::Lda, AbsoluteY, 4, {0xb9}); set(Op::Lda, AbsoluteX, 4, {0xbd});
        set(Op::Cmp, IndexedIndirect, 6, {0xc1}); set(Op::Cmp, ZeroPage, 3, {0xc5});
        set(Op::Cmp, Immediate, 2, {0xc9}); set(Op::Cmp, Absolute, 4, {0xcd});
        set(Op::Cmp, IndirectIndexed, 5, {0xd1}); set(Op::Cmp, ZeroPageX, 4, {0xd5});
        set(Op::Cmp, AbsoluteY, 4, {0xd9}); set(Op::Cmp, AbsoluteX, 4, {0xdd});
        set(Op::Sbc, IndexedIndirect, 6, {0xe1}); set(Op::Sbc, ZeroPage, 3, {0xe5});
        set(Op::Sbc, Immediate, 2, {0xe9, 0xeb}); set(Op::Sbc, Absolute, 4, {0xed});
        set(Op::Sbc, IndirectIndexed, 5, {0xf1}); set(Op::Sbc, ZeroPageX, 4, {0xf5});
        set(Op::Sbc, AbsoluteY, 4, {0xf9}); set(Op::Sbc, AbsoluteX, 4, {0xfd});

        set(Op::Asl, ZeroPage, 5, {0x06}); set(Op::Asl, Accumulator, 2, {0x0a});
        set(Op::Asl, Absolute, 6, {0x0e}); set(Op::Asl, ZeroPageX, 6, {0x16});
        set(Op::Asl, AbsoluteX, 7, {0x1e}); set(Op::Rol, ZeroPage, 5, {0x26});
        set(Op::Rol, Accumulator, 2, {0x2a}); set(Op::Rol, Absolute, 6, {0x2e});
        set(Op::Rol, ZeroPageX, 6, {0x36}); set(Op::Rol, AbsoluteX, 7, {0x3e});
        set(Op::Lsr, ZeroPage, 5, {0x46}); set(Op::Lsr, Accumulator, 2, {0x4a});
        set(Op::Lsr, Absolute, 6, {0x4e}); set(Op::Lsr, ZeroPageX, 6, {0x56});
        set(Op::Lsr, AbsoluteX, 7, {0x5e}); set(Op::Ror, ZeroPage, 5, {0x66});
        set(Op::Ror, Accumulator, 2, {0x6a}); set(Op::Ror, Absolute, 6, {0x6e});
        set(Op::Ror, ZeroPageX, 6, {0x76}); set(Op::Ror, AbsoluteX, 7, {0x7e});
        set(Op::Stx, ZeroPage, 3, {0x86}); set(Op::Stx, Absolute, 4, {0x8e});
        set(Op::Stx, ZeroPageY, 4, {0x96}); set(Op::Ldx, Immediate, 2, {0xa2});
        set(Op::Ldx, ZeroPage, 3, {0xa6}); set(Op::Ldx, Absolute, 4, {0xae});
        set(Op::Ldx, ZeroPageY, 4, {0xb6}); set(Op::Ldx, AbsoluteY, 4, {0xbe});
        set(Op::Dec, ZeroPage, 5, {0xc6}); set(Op::Dec, Absolute, 6, {0xce});
        set(Op::Dec, ZeroPageX, 6, {0xd6}); set(Op::Dec, AbsoluteX, 7, {0xde});
        set(Op::Inc, ZeroPage, 5, {0xe6}); set(Op::Inc, Absolute, 6, {0xee});
        set(Op::Inc, ZeroPageX, 6, {0xf6}); set(Op::Inc, AbsoluteX, 7, {0xfe});
        set(Op::Sty, ZeroPage, 3, {0x84}); set(Op::Sty, Absolute, 4, {0x8c});
        set(Op::Sty, ZeroPageX, 4, {0x94}); set(Op::Ldy, Immediate, 2, {0xa0});
        set(Op::Ldy, ZeroPage, 3, {0xa4}); set(Op::Ldy, Absolute, 4, {0xac});
        set(Op::Ldy, ZeroPageX, 4, {0xb4}); set(Op::Ldy, AbsoluteX, 4, {0xbc});
        set(Op::Cpy, Immediate, 2, {0xc0}); set(Op::Cpy, ZeroPage, 3, {0xc4});
        set(Op::Cpy, Absolute, 4, {0xcc}); set(Op::Cpx, Immediate, 2, {0xe0});
        set(Op::Cpx, ZeroPage, 3, {0xe4}); set(Op::Cpx, Absolute, 4, {0xec});
        set(Op::Bit, ZeroPage, 3, {0x24}); set(Op::Bit, Absolute, 4, {0x2c});

        set(Op::Brk, Implied, 7, {0x00}); set(Op::Jmp, Absolute, 3, {0x4c});
        set(Op::Jmp, Indirect, 5, {0x6c}); set(Op::Jsr, Absolute, 6, {0x20});
        set(Op::Rti, Implied, 6, {0x40}); set(Op::Rts, Implied, 6, {0x60});
        set(Op::Bcc, Relative, 2, {0x90}); set(Op::Bcs, Relative, 2, {0xb0});
        set(Op::Beq, Relative, 2, {0xf0}); set(Op::Bmi, Relative, 2, {0x30});
        set(Op::Bne, Relative, 2, {0xd0}); set(Op::Bpl, Relative, 2, {0x10});
        set(Op::Bvc, Relative, 2, {0x50}); set(Op::Bvs, Relative, 2, {0x70});
        set(Op::Clc, Implied, 2, {0x18}); set(Op::Cld, Implied, 2, {0xd8});
        set(Op::Cli, Implied, 2, {0x58}); set(Op::Clv, Implied, 2, {0xb8});
        set(Op::Sec, Implied, 2, {0x38}); set(Op::Sed, Implied, 2, {0xf8});
        set(Op::Sei, Implied, 2, {0x78}); set(Op::Tax, Implied, 2, {0xaa});
        set(Op::Tay, Implied, 2, {0xa8}); set(Op::Tsx, Implied, 2, {0xba});
        set(Op::Txa, Implied, 2, {0x8a}); set(Op::Txs, Implied, 2, {0x9a});
        set(Op::Tya, Implied, 2, {0x98}); set(Op::Dex, Implied, 2, {0xca});
        set(Op::Dey, Implied, 2, {0x88}); set(Op::Inx, Implied, 2, {0xe8});
        set(Op::Iny, Implied, 2, {0xc8}); set(Op::Pha, Implied, 3, {0x48});
        set(Op::Php, Implied, 3, {0x08}); set(Op::Pla, Implied, 4, {0x68});
        set(Op::Plp, Implied, 4, {0x28}); set(Op::Nop, Implied, 2, {0xea});
        return result;
}();

const std::array<Instruction, 256>& instructions() { return InstructionTable; }
}

Cpu6502::Cpu6502(CpuBus& bus) : bus_(bus), nes_(nullptr) {}

void Cpu6502::reset() {
    a_ = x_ = y_ = 0;
    sp_ = 0xfd;
    status_ = InterruptDisable | Unused;
    pc_ = static_cast<std::uint16_t>(readMemory(0xfffc) |
        (static_cast<std::uint16_t>(readMemory(0xfffd)) << 8));
    totalCycles_ = 0;
    irqLine_ = false;
}

std::uint64_t Cpu6502::totalCycles() const { return totalCycles_; }

std::uint8_t Cpu6502::fetch() { return readMemory(pc_++); }

std::uint16_t Cpu6502::address(std::uint8_t mode, bool& pageCrossed) {
    switch (mode) {
    case Immediate: return pc_++;
    case ZeroPage: return fetch();
    case ZeroPageX: return static_cast<std::uint8_t>(fetch() + x_);
    case ZeroPageY: return static_cast<std::uint8_t>(fetch() + y_);
    case Absolute: {
        const auto low = fetch();
        return static_cast<std::uint16_t>(low | (fetch() << 8));
    }
    case AbsoluteX:
    case AbsoluteY: {
        const auto base = address(Absolute, pageCrossed);
        const auto result = static_cast<std::uint16_t>(base + (mode == AbsoluteX ? x_ : y_));
        pageCrossed = (base & 0xff00) != (result & 0xff00);
        return result;
    }
    case IndexedIndirect: {
        const auto pointer = static_cast<std::uint8_t>(fetch() + x_);
        const auto low = readMemory(pointer);
        return static_cast<std::uint16_t>(low |
            (static_cast<std::uint16_t>(readMemory(static_cast<std::uint8_t>(pointer + 1))) << 8));
    }
    case IndirectIndexed: {
        const auto pointer = fetch();
        const auto base = static_cast<std::uint16_t>(readMemory(pointer) |
            (static_cast<std::uint16_t>(readMemory(static_cast<std::uint8_t>(pointer + 1))) << 8));
        const auto result = static_cast<std::uint16_t>(base + y_);
        pageCrossed = (base & 0xff00) != (result & 0xff00);
        return result;
    }
    case Indirect: return address(Absolute, pageCrossed);
    case Relative: return fetch();
    default: return 0;
    }
}

void Cpu6502::push(std::uint8_t value) {
    writeMemory(static_cast<std::uint16_t>(0x0100 | sp_), value);
    --sp_;
}

std::uint8_t Cpu6502::pop() {
    ++sp_;
    return readMemory(static_cast<std::uint16_t>(0x0100 | sp_));
}

void Cpu6502::setFlag(Flag flagValue, bool value) {
    if (value) status_ |= flagValue;
    else status_ &= static_cast<std::uint8_t>(~flagValue);
    status_ |= Unused;
}

bool Cpu6502::flag(Flag flagValue) const { return (status_ & flagValue) != 0; }

void Cpu6502::setZeroNegative(std::uint8_t value) {
    status_ = static_cast<std::uint8_t>((status_ & ~(Zero | Negative)) |
        (value == 0 ? Zero : 0) | (value & Negative) | Unused);
}

void Cpu6502::adc(std::uint8_t value) {
    const auto sum = static_cast<std::uint16_t>(a_) + value + (flag(Carry) ? 1 : 0);
    const auto result = static_cast<std::uint8_t>(sum);
    setFlag(Carry, sum > 0xff);
    setFlag(Overflow, ((~(a_ ^ value) & (a_ ^ result)) & 0x80) != 0);
    a_ = result;
    setZeroNegative(a_);
}

void Cpu6502::compare(std::uint8_t left, std::uint8_t right) {
    setFlag(Carry, left >= right);
    setZeroNegative(static_cast<std::uint8_t>(left - right));
}

void Cpu6502::branch(bool condition, std::uint8_t& cycles, std::int8_t displacement) {
    if (condition) {
        const auto oldPc = pc_;
        pc_ = static_cast<std::uint16_t>(pc_ + displacement);
        ++cycles;
        if ((oldPc & 0xff00) != (pc_ & 0xff00)) ++cycles;
    }
}

std::uint8_t Cpu6502::step() {
    if (irqLine_ && !flag(InterruptDisable)) {
        push(static_cast<std::uint8_t>(pc_ >> 8));
        push(static_cast<std::uint8_t>(pc_));
        push((status_ & ~Break) | Unused);
        setFlag(InterruptDisable, true);
        pc_ = static_cast<std::uint16_t>(readMemory(0xfffe) |
            (static_cast<std::uint16_t>(readMemory(0xffff)) << 8));
        totalCycles_ += 7;
        return 7;
    }

    const auto opcode = fetch();
    const auto instruction = instructions()[opcode];
    auto cycles = instruction.cycles;
    bool pageCrossed = false;
    const auto operandAddress = instruction.mode == Implied || instruction.mode == Accumulator
        ? 0 : address(instruction.mode, pageCrossed);
    const auto value = instruction.readsOperand ? readMemory(operandAddress) : 0;
    const auto store = [this, operandAddress](std::uint8_t result) {
        writeMemory(operandAddress, result);
    };

    switch (instruction.op) {
    case Op::Ora: a_ |= value; setZeroNegative(a_); break;
    case Op::And: a_ &= value; setZeroNegative(a_); break;
    case Op::Eor: a_ ^= value; setZeroNegative(a_); break;
    case Op::Adc: adc(value); break;
    case Op::Sbc: adc(static_cast<std::uint8_t>(~value)); break;
    case Op::Lda: a_ = value; setZeroNegative(a_); break;
    case Op::Ldx: x_ = value; setZeroNegative(x_); break;
    case Op::Ldy: y_ = value; setZeroNegative(y_); break;
    case Op::Sta: store(a_); break;
    case Op::Stx: store(x_); break;
    case Op::Sty: store(y_); break;
    case Op::Cmp: compare(a_, value); break;
    case Op::Cpx: compare(x_, value); break;
    case Op::Cpy: compare(y_, value); break;
    case Op::Bit:
        setFlag(Zero, (a_ & value) == 0); setFlag(Overflow, (value & 0x40) != 0);
        setFlag(Negative, (value & 0x80) != 0); break;
    case Op::Asl: {
        auto result = instruction.mode == Accumulator ? a_ : value;
        setFlag(Carry, (result & 0x80) != 0); result <<= 1; setZeroNegative(result);
        if (instruction.mode == Accumulator) a_ = result; else store(result);
        break;
    }
    case Op::Lsr: {
        auto result = instruction.mode == Accumulator ? a_ : value;
        setFlag(Carry, (result & 1) != 0); result >>= 1; setZeroNegative(result);
        if (instruction.mode == Accumulator) a_ = result; else store(result);
        break;
    }
    case Op::Rol: {
        auto result = instruction.mode == Accumulator ? a_ : value;
        const bool carry = flag(Carry); setFlag(Carry, (result & 0x80) != 0);
        result = static_cast<std::uint8_t>((result << 1) | carry); setZeroNegative(result);
        if (instruction.mode == Accumulator) a_ = result; else store(result);
        break;
    }
    case Op::Ror: {
        auto result = instruction.mode == Accumulator ? a_ : value;
        const bool carry = flag(Carry); setFlag(Carry, (result & 1) != 0);
        result = static_cast<std::uint8_t>((result >> 1) | (carry ? 0x80 : 0));
        setZeroNegative(result); if (instruction.mode == Accumulator) a_ = result; else store(result);
        break;
    }
    case Op::Inc: { const auto result = static_cast<std::uint8_t>(value + 1); store(result); setZeroNegative(result); break; }
    case Op::Dec: { const auto result = static_cast<std::uint8_t>(value - 1); store(result); setZeroNegative(result); break; }
    case Op::Jmp:
        if (instruction.mode == Indirect) {
            const auto low = readMemory(operandAddress);
            const auto highAddress = static_cast<std::uint16_t>((operandAddress & 0xff00) |
                static_cast<std::uint8_t>(operandAddress + 1));
            pc_ = static_cast<std::uint16_t>(low | (readMemory(highAddress) << 8));
        } else pc_ = operandAddress;
        break;
    case Op::Jsr: --pc_; push(static_cast<std::uint8_t>(pc_ >> 8)); push(static_cast<std::uint8_t>(pc_)); pc_ = operandAddress; break;
    case Op::Rts: {
        const auto low = pop();
        const auto high = pop();
        pc_ = static_cast<std::uint16_t>((low | (high << 8)) + 1);
        break;
    }
    case Op::Rti: status_ = static_cast<std::uint8_t>((pop() & ~Break) | Unused); pc_ = pop(); pc_ |= static_cast<std::uint16_t>(pop()) << 8; break;
    case Op::Brk: ++pc_; push(static_cast<std::uint8_t>(pc_ >> 8)); push(static_cast<std::uint8_t>(pc_));
        push(status_ | Break | Unused); setFlag(InterruptDisable, true);
        pc_ = static_cast<std::uint16_t>(readMemory(0xfffe) | (readMemory(0xffff) << 8)); break;
    case Op::Bcc: branch(!flag(Carry), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Bcs: branch(flag(Carry), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Beq: branch(flag(Zero), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Bne: branch(!flag(Zero), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Bmi: branch(flag(Negative), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Bpl: branch(!flag(Negative), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Bvc: branch(!flag(Overflow), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Bvs: branch(flag(Overflow), cycles, static_cast<std::int8_t>(operandAddress)); break;
    case Op::Clc: setFlag(Carry, false); break; case Op::Sec: setFlag(Carry, true); break;
    case Op::Cli: setFlag(InterruptDisable, false); break; case Op::Sei: setFlag(InterruptDisable, true); break;
    case Op::Cld: setFlag(Decimal, false); break; case Op::Sed: setFlag(Decimal, true); break;
    case Op::Clv: setFlag(Overflow, false); break;
    case Op::Tax: x_ = a_; setZeroNegative(x_); break; case Op::Tay: y_ = a_; setZeroNegative(y_); break;
    case Op::Tsx: x_ = sp_; setZeroNegative(x_); break; case Op::Txa: a_ = x_; setZeroNegative(a_); break;
    case Op::Txs: sp_ = x_; break; case Op::Tya: a_ = y_; setZeroNegative(a_); break;
    case Op::Dex: --x_; setZeroNegative(x_); break; case Op::Dey: --y_; setZeroNegative(y_); break;
    case Op::Inx: ++x_; setZeroNegative(x_); break; case Op::Iny: ++y_; setZeroNegative(y_); break;
    case Op::Pha: push(a_); break; case Op::Php: push(status_ | Break | Unused); break;
    case Op::Pla: a_ = pop(); setZeroNegative(a_); break;
    case Op::Plp: status_ = static_cast<std::uint8_t>((pop() & ~Break) | Unused); break;
    case Op::Invalid: case Op::Nop: break;
    }

    if (pageCrossed && (instruction.op == Op::Lda || instruction.op == Op::Ldx ||
        instruction.op == Op::Ldy || instruction.op == Op::Adc || instruction.op == Op::Sbc ||
        instruction.op == Op::And || instruction.op == Op::Ora || instruction.op == Op::Eor ||
        instruction.op == Op::Cmp)) ++cycles;
    totalCycles_ += cycles;
    return cycles;
}

std::uint8_t Cpu6502::nmi() {
    push(static_cast<std::uint8_t>(pc_ >> 8));
    push(static_cast<std::uint8_t>(pc_));
    push((status_ & ~Break) | Unused);
    setFlag(InterruptDisable, true);
    pc_ = static_cast<std::uint16_t>(readMemory(0xfffa) |
        (static_cast<std::uint16_t>(readMemory(0xfffb)) << 8));
    totalCycles_ += 7;
    return 7;
}

void Cpu6502::setIrqLine(bool asserted) { irqLine_ = asserted; }

std::uint8_t Cpu6502::readMemory(std::uint16_t address) {
    return nes_ ? nes_->cpuReadFast(address) : bus_.cpuRead(address);
}

void Cpu6502::writeMemory(std::uint16_t address, std::uint8_t value) {
    if (nes_) nes_->cpuWriteFast(address, value);
    else bus_.cpuWrite(address, value);
}