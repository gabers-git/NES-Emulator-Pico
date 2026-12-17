#include "ppu.hpp"
#include "cartridge.hpp"

#include <algorithm>

#ifdef PICO_ON_DEVICE
#include "pico/multicore.h"
#include "pico/time.h"
#endif

namespace {
#ifdef PICO_ON_DEVICE
constexpr std::uint32_t RenderWorkerReady = 0x10000;
constexpr std::uint32_t RenderJobComplete = 0x10001;
Ppu* renderWorkerPpu = nullptr;
#endif

constexpr std::uint16_t rgb565(std::uint32_t color) {
    return static_cast<std::uint16_t>(((color >> 8) & 0xf800) |
        ((color >> 5) & 0x07e0) | ((color >> 3) & 0x001f));
}

constexpr std::uint16_t reversePixelBits(std::uint16_t pixel) {
    std::uint16_t reversed = 0;
    for (int bit = 0; bit < 16; ++bit) {
        reversed = static_cast<std::uint16_t>((reversed << 1) | (pixel & 1));
        pixel >>= 1;
    }
    return reversed;
}

constexpr std::uint16_t colors[64] = {
    rgb565(0x666666), rgb565(0x002a88), rgb565(0x1412a7), rgb565(0x3b00a4),
    rgb565(0x5c007e), rgb565(0x6e0040), rgb565(0x6c0700), rgb565(0x561d00),
    rgb565(0x333500), rgb565(0x0b4800), rgb565(0x005200), rgb565(0x004f08),
    rgb565(0x00404d), rgb565(0x000000), rgb565(0x000000), rgb565(0x000000),
    rgb565(0xadadad), rgb565(0x155fd9), rgb565(0x4240ff), rgb565(0x7527fe),
    rgb565(0xa01acc), rgb565(0xb71e7b), rgb565(0xb53120), rgb565(0x994e00),
    rgb565(0x6b6d00), rgb565(0x388700), rgb565(0x0c9300), rgb565(0x008f32),
    rgb565(0x007c8d), rgb565(0x000000), rgb565(0x000000), rgb565(0x000000),
    rgb565(0xffffff), rgb565(0x64b0ff), rgb565(0x9290ff), rgb565(0xc676ff),
    rgb565(0xf36aff), rgb565(0xfe6ecc), rgb565(0xfe8170), rgb565(0xea9e22),
    rgb565(0xbcbe00), rgb565(0x88d800), rgb565(0x5ce430), rgb565(0x45e082),
    rgb565(0x48cdde), rgb565(0x4f4f4f), rgb565(0x000000), rgb565(0x000000),
    rgb565(0xffffff), rgb565(0xc0dfff), rgb565(0xd3d2ff), rgb565(0xe8c8ff),
    rgb565(0xfbc2ff), rgb565(0xfec4ea), rgb565(0xfeccc5), rgb565(0xf7d8a5),
    rgb565(0xe4e594), rgb565(0xcfef96), rgb565(0xbdf4ab), rgb565(0xb3f3cc),
    rgb565(0xb5ebf2), rgb565(0xb8b8b8), rgb565(0x000000), rgb565(0x000000)
};
}

Ppu::Ppu() { reset(); }

void Ppu::enableAsyncRendering() {
#ifdef PICO_ON_DEVICE
    if (asyncRendering_) return;
    renderWorkerPpu = this;
    multicore_launch_core1(renderWorker);
    while (multicore_fifo_pop_blocking() != RenderWorkerReady) tight_loop_contents();
    asyncRendering_ = true;
#endif
}

#ifdef PICO_ON_DEVICE
void Ppu::renderWorker() {
    multicore_fifo_push_blocking(RenderWorkerReady);
    while (true) {
        const auto scanline = multicore_fifo_pop_blocking();
        renderWorkerPpu->renderScanline(static_cast<int>(scanline));
        multicore_fifo_push_blocking(RenderJobComplete);
    }
}
#endif

void Ppu::waitForRender() {
#ifdef PICO_ON_DEVICE
    if (!renderJobPending_) return;
    while (multicore_fifo_pop_blocking() != RenderJobComplete) tight_loop_contents();
    renderJobPending_ = false;
#endif
}

void Ppu::scheduleRenderScanline(int y) {
#ifdef PICO_ON_DEVICE
    if (asyncRendering_) {
        waitForRender();
        renderJobPending_ = true;
        multicore_fifo_push_blocking(static_cast<std::uint32_t>(y));
        return;
    }
#endif
    renderScanline(y);
}

void Ppu::reset() {
    waitForRender();
    nametable_.fill(0); palette_.fill(0); oam_.fill(0); chr_.fill(0); framePixels_.fill(0);
    onScreenSprites_ = ~std::uint64_t{0};
    control_ = mask_ = status_ = oamAddress_ = openBus_ = readBuffer_ = 0;
    vramAddress_ = tempAddress_ = 0; fineX_ = 0; writeSecond_ = false;
    frameOutput_ = nullptr;
    dot_ = scanline_ = 0; frameCount_ = 0; frameReady_ = false;
    renderTimeUs_ = 0;
    chrWritable_ = true; nmiPending_ = false; scanlinePending_ = true;
    updatePaletteColors();
    rebuildChrRows();
}

bool Ppu::clock(int cycles) {
    bool scanlineClock = false;
    if (scanlinePending_ && scanline_ < Height) {
        scheduleRenderScanline(scanline_);
        scanlinePending_ = false;
    }
    if (cycles <= 0) return false;

    if (scanline_ < Height && (mask_ & 0x18) && cycles < 256 - dot_) {
        dot_ += cycles;
        return false;
    }
    if (scanline_ < Height && dot_ >= 260 && cycles < 341 - dot_) {
        dot_ += cycles;
        return false;
    }

    int nextEvent = 341 - dot_;
    if ((scanline_ == 241 || scanline_ == 261) && dot_ < 1)
        nextEvent = std::min(nextEvent, 1 - dot_);
    if ((mask_ & 0x18) && (scanline_ < 240 || scanline_ == 261)) {
        if (dot_ < 256) nextEvent = std::min(nextEvent, 256 - dot_);
        if (dot_ < 257) nextEvent = std::min(nextEvent, 257 - dot_);
        if (dot_ < 260) nextEvent = std::min(nextEvent, 260 - dot_);
        if (scanline_ == 261 && dot_ >= 280 && dot_ < 305)
            nextEvent = std::min(nextEvent, 1);
        else if (scanline_ == 261 && dot_ < 280)
            nextEvent = std::min(nextEvent, 280 - dot_);
    }
    if (cycles < nextEvent) {
        dot_ += cycles;
        return false;
    }

    while (cycles > 0) {
        nextEvent = 341;
        if ((scanline_ == 241 || scanline_ == 261) && dot_ < 1) nextEvent = 1;
        if ((mask_ & 0x18) && (scanline_ < 240 || scanline_ == 261)) {
            if (dot_ < 256) nextEvent = std::min(nextEvent, 256);
            if (dot_ < 257) nextEvent = std::min(nextEvent, 257);
            if (dot_ < 260) nextEvent = std::min(nextEvent, 260);
            if (scanline_ == 261 && dot_ >= 280 && dot_ < 305)
                nextEvent = std::min(nextEvent, dot_ + 1);
            else if (scanline_ == 261 && dot_ < 280)
                nextEvent = std::min(nextEvent, 280);
        }
        const auto step = std::min(cycles, nextEvent - dot_);
        dot_ += step;
        cycles -= step;
        if (dot_ == 1 && scanline_ == 241) {
            waitForRender();
            status_ |= 0x80;
            if (control_ & 0x80) nmiPending_ = true;
        }
        if (dot_ == 1 && scanline_ == 261) {
            waitForRender();
            status_ &= 0x1f;
        }
        if ((mask_ & 0x18) && (scanline_ < 240 || scanline_ == 261)) {
            if (dot_ == 256) incrementScrollY();
            if (dot_ == 257) copyHorizontalScroll();
            if (scanline_ == 261 && dot_ >= 280 && dot_ < 305) copyVerticalScroll();
            if (dot_ == 260) scanlineClock = true;
        }
        if (dot_ == 260 && cartridge_) cartridge_->ppuAddressChanged(0x1000);
        if (dot_ >= 341 && cartridge_) cartridge_->ppuAddressChanged(0x0000);
        if (dot_ >= 341) {
            dot_ = 0;
            ++scanline_;
            scanlinePending_ = true;
            if (scanline_ >= 262) {
                scanline_ = 0;
                ++frameCount_;
                frameReady_ = true;
            }
            if (scanlinePending_ && scanline_ < Height && !frameReady_) {
                scheduleRenderScanline(scanline_);
                scanlinePending_ = false;
            }
        }
    }
    return scanlineClock;
}

bool Ppu::frameReady() const { return frameReady_; }
void Ppu::clearFrameReady() { frameReady_ = false; }
void Ppu::setPioPixelEncoding(bool enabled) {
    waitForRender();
    if (pioPixelEncoding_ == enabled) return;
    pioPixelEncoding_ = enabled;
    updatePaletteColors();
}
std::uint32_t Ppu::takeRenderTimeUs() {
    waitForRender();
    const auto elapsed = renderTimeUs_;
    renderTimeUs_ = 0;
    return elapsed;
}
void Ppu::setFrameOutput(std::uint16_t* output) { waitForRender(); frameOutput_ = output; }
void Ppu::setMirroring(bool vertical) { waitForRender(); verticalMirroring_ = vertical; }
void Ppu::loadChr(const std::uint8_t* data, std::size_t size, bool writable) {
    waitForRender();
    chr_.fill(0);
    chrRom_ = writable ? nullptr : data;
    chrRomSize_ = writable ? 0 : size;
    chrWritable_ = writable;
    const auto bankCount = chrRomSize_ ? chrRomSize_ / 0x400 : chr_.size() / 0x400;
    for (std::size_t slot = 0; slot < chrBankOffsets_.size(); ++slot)
        chrBankOffsets_[slot] = (slot % bankCount) * 0x400;
    rebuildChrRows();
}
void Ppu::setChrBanks(const std::array<std::uint16_t, 8>& banks) {
    waitForRender();
    const auto bankCount = chrRomSize_ ? chrRomSize_ / 0x400 : chr_.size() / 0x400;
    for (std::size_t slot = 0; slot < chrBankOffsets_.size(); ++slot) {
        const auto offset = (banks[slot] % bankCount) * 0x400;
        if (chrBankOffsets_[slot] != offset) {
            chrBankOffsets_[slot] = offset;
            decodeChrSlot(slot);
        }
    }
}
bool Ppu::consumeNmi() { const bool pending = nmiPending_; nmiPending_ = false; return pending; }

std::uint16_t Ppu::mirrorNametable(std::uint16_t address) const {
    const auto relative = static_cast<std::uint16_t>((address - 0x2000) & 0x0fff);
    const auto table = relative / 0x400;
    const auto offset = relative & 0x3ff;
    const auto physical = verticalMirroring_ ? (table & 1) : (table >> 1);
    return static_cast<std::uint16_t>(physical * 0x400 + offset);
}

void Ppu::incrementScrollY() {
    waitForRender();
    if ((vramAddress_ & 0x7000) != 0x7000) {
        vramAddress_ += 0x1000;
        return;
    }
    vramAddress_ &= static_cast<std::uint16_t>(~0x7000);
    auto coarseY = static_cast<std::uint8_t>((vramAddress_ & 0x03e0) >> 5);
    if (coarseY == 29) {
        coarseY = 0;
        vramAddress_ ^= 0x0800;
    } else if (coarseY == 31) {
        coarseY = 0;
    } else {
        ++coarseY;
    }
    vramAddress_ = static_cast<std::uint16_t>((vramAddress_ & ~0x03e0) | (coarseY << 5));
}

void Ppu::copyHorizontalScroll() {
    waitForRender();
    vramAddress_ = static_cast<std::uint16_t>((vramAddress_ & ~0x041f) | (tempAddress_ & 0x041f));
}

void Ppu::copyVerticalScroll() {
    waitForRender();
    vramAddress_ = static_cast<std::uint16_t>((vramAddress_ & ~0x7be0) | (tempAddress_ & 0x7be0));
}

std::uint8_t Ppu::patternRead(std::uint16_t address) const {
    if (cartridge_) return cartridge_->ppuRead(address);
    const auto slot = (address & 0x1fff) / 0x400;
    const auto offset = chrBankOffsets_[slot] + (address & 0x03ff);
    if (chrRom_) return chrRom_[offset];
    return chr_[offset];
}

void Ppu::patternWrite(std::uint16_t address, std::uint8_t value) {
    if (cartridge_) {
        cartridge_->ppuWrite(address, value);
        const std::size_t slot = (address & 0x1fff) / 0x400;
        const std::size_t tile = ((address & 0x3ff) >> 4) & 0x3f;
        const std::size_t row = address & 7;
        decodeChrRow(slot, tile, row);
        return;
    }
    if (chrWritable_) {
        const auto slot = (address & 0x1fff) / 0x400;
        const auto bankOffset = chrBankOffsets_[slot];
        const auto patternOffset = address & 0x03ff;
        const auto offset = bankOffset + patternOffset;
        chr_[offset] = value;
        const auto tile = (patternOffset >> 4) & 0x3f;
        const auto row = patternOffset & 7;
        for (std::size_t cachedSlot = 0; cachedSlot < chrBankOffsets_.size(); ++cachedSlot) {
            if (chrBankOffsets_[cachedSlot] == bankOffset)
                decodeChrRow(cachedSlot, tile, row);
        }
    }
}

void Ppu::decodeChrRow(std::size_t slot, std::size_t tile, std::size_t row) {
    const auto base = static_cast<std::uint16_t>(slot * 0x400 + tile * 16 + row);
    std::uint8_t low;
    std::uint8_t high;
    if (cartridge_) {
        low = cartridge_->ppuRead(base);
        high = cartridge_->ppuRead(static_cast<std::uint16_t>(base + 8));
    } else {
        const auto offset = chrBankOffsets_[slot] + tile * 16 + row;
        const auto* source = chrRom_ ? chrRom_ : chr_.data();
        low = source[offset];
        high = source[offset + 8];
    }
    std::uint16_t decoded = 0;
    for (std::size_t column = 0; column < 8; ++column) {
        const auto bit = 7 - column;
        const auto pixel = static_cast<std::uint16_t>(
            ((low >> bit) & 1) | (((high >> bit) & 1) << 1));
        decoded |= static_cast<std::uint16_t>(pixel << (column * 2));
    }
    decodedChrRows_[slot * 512 + tile * 8 + row] = decoded;
}

void Ppu::decodeChrSlot(std::size_t slot) {
    for (std::size_t tile = 0; tile < 64; ++tile)
        for (std::size_t row = 0; row < 8; ++row)
            decodeChrRow(slot, tile, row);
}

void Ppu::rebuildChrRows() {
    for (std::size_t slot = 0; slot < chrBankOffsets_.size(); ++slot)
        decodeChrSlot(slot);
}

std::uint8_t Ppu::paletteRead(std::uint16_t address) const {
    auto index = static_cast<std::uint8_t>(address & 0x1f);
    if ((index & 0x13) == 0x10) index &= 0x0f;
    return palette_[index] & 0x3f;
}

std::uint8_t Ppu::readMemory(std::uint16_t address) {
    waitForRender();
    address &= 0x3fff;
    if (address < 0x2000) return patternRead(address);
    if (address < 0x3f00) return nametable_[mirrorNametable(address)];
    return paletteRead(address);
}

void Ppu::writeMemory(std::uint16_t address, std::uint8_t value) {
    address &= 0x3fff;
    if (address < 0x2000) patternWrite(address, value);
    else if (address < 0x3f00) nametable_[mirrorNametable(address)] = value;
    else {
        auto index = static_cast<std::uint8_t>(address & 0x1f);
        if ((index & 0x13) == 0x10) index &= 0x0f;
        palette_[index] = value & 0x3f;
        updatePaletteColors();
    }
}

std::uint8_t Ppu::cpuReadRegister(std::uint16_t address) {
    waitForRender();
    switch (address & 7) {
    case 2: {
        const auto result = static_cast<std::uint8_t>((status_ & 0xe0) | (openBus_ & 0x1f));
        status_ &= 0x7f; nmiPending_ = false; writeSecond_ = false; openBus_ = result; return result;
    }
    case 4: openBus_ = oam_[oamAddress_]; return openBus_;
    case 7: {
        const auto addressValue = vramAddress_ & 0x3fff;
        const auto value = readMemory(addressValue);
        const auto result = addressValue >= 0x3f00 ? value : readBuffer_;
        readBuffer_ = addressValue >= 0x3f00 ? readMemory(addressValue - 0x1000) : value;
        vramAddress_ = static_cast<std::uint16_t>((vramAddress_ + ((control_ & 4) ? 32 : 1)) & 0x7fff);
        openBus_ = result; return result;
    }
    default: return openBus_;
    }
}

void Ppu::cpuWriteRegister(std::uint16_t address, std::uint8_t value) {
    waitForRender();
    openBus_ = value;
    switch (address & 7) {
    case 0:
        control_ = value;
        tempAddress_ = static_cast<std::uint16_t>((tempAddress_ & 0xf3ff) | ((value & 3) << 10));
        if ((value & 0x80) && (status_ & 0x80)) nmiPending_ = true;
        break;
    case 1: mask_ = value; break;
    case 3: oamAddress_ = value; break;
    case 4: dmaWrite(value); break;
    case 5:
        if (!writeSecond_) {
            fineX_ = value & 7;
            tempAddress_ = static_cast<std::uint16_t>((tempAddress_ & 0x7fe0) | (value >> 3));
        } else {
            tempAddress_ = static_cast<std::uint16_t>((tempAddress_ & 0x0c1f) |
                ((value & 0xf8) << 2) | ((value & 7) << 12));
        }
        writeSecond_ = !writeSecond_;
        break;
    case 6:
        if (!writeSecond_) tempAddress_ = static_cast<std::uint16_t>((tempAddress_ & 0x00ff) | ((value & 0x3f) << 8));
        else { tempAddress_ = static_cast<std::uint16_t>((tempAddress_ & 0x7f00) | value); vramAddress_ = tempAddress_; }
        writeSecond_ = !writeSecond_;
        break;
    case 7:
        writeMemory(vramAddress_, value);
        vramAddress_ = static_cast<std::uint16_t>((vramAddress_ + ((control_ & 4) ? 32 : 1)) & 0x7fff);
        break;
    default: break;
    }
}

void Ppu::dmaWrite(std::uint8_t value) {
    waitForRender();
    const auto address = oamAddress_++;
    oam_[address] = value;
    if ((address & 3) == 0) {
        const auto bit = std::uint64_t{1} << (address >> 2);
        const auto top = static_cast<std::uint8_t>(value + 1);
        if (top < Height) onScreenSprites_ |= bit;
        else onScreenSprites_ &= ~bit;
    }
}

void Ppu::render(std::uint16_t* output) {
    waitForRender();
    const auto* source = frameOutput_ ? frameOutput_ : framePixels_.data();
    if (source != output) std::copy(source, source + framePixels_.size(), output);
}

void Ppu::renderScanline(int y) {
#ifdef PICO_ON_DEVICE
    const auto renderStartUs = time_us_32();
#endif
    auto* output = frameOutput_ ? frameOutput_ : framePixels_.data();

    const auto scrollX = static_cast<int>((vramAddress_ & 0x001f) * 8 + fineX_);
    const auto scrollY = static_cast<int>(((vramAddress_ >> 5) & 0x1f) * 8 + ((vramAddress_ >> 12) & 7));
    const auto baseX = ((vramAddress_ >> 10) & 1) * 256 + scrollX;
    const auto worldY = (((vramAddress_ >> 11) & 1) * 240 + scrollY) % 480;
    const bool showBackground = (mask_ & 0x08) != 0;
    const bool showSprites = (mask_ & 0x10) != 0;
    const auto backgroundPattern = (control_ & 0x10) ? 0x1000 : 0;

    const int localY = worldY % 240;
    const auto tileY = localY / 8;
    const auto row = localY & 7;
    const auto tableY = worldY / 240;
    const auto tableBase = tableY * 0x800;
    std::uint64_t opaqueBackground[4]{};
    if (!showBackground) {
        std::fill_n(output + y * Width, Width, paletteColors_[0]);
    } else {
        int x = 0;
        while (x < Width) {
            if (x < 8 && !(mask_ & 0x02)) {
                const int count = 8 - x;
                std::fill_n(output + y * Width + x, count, paletteColors_[0]);
                x += count;
                continue;
            }
            const int worldX = (baseX + x) & 0x1ff;
            const int tableIndex = worldX / 256;
            const int tileX = (worldX & 0xff) >> 3;
            const auto table = static_cast<std::uint16_t>(tableBase + tableIndex * 0x400);
            const auto nameAddress = static_cast<std::uint16_t>(0x2000 + table + tileY * 32 + tileX);
            const auto tile = nametable_[mirrorNametable(nameAddress)];
            const auto patternAddress = backgroundPattern + tile * 16 + row;
            const auto patternSlot = static_cast<std::size_t>(patternAddress >> 10);
            const auto patternOffset = static_cast<std::size_t>(patternAddress) & 0x03ff;
            const auto decodedRow = decodedChrRows_[patternSlot * 512 +
                (patternOffset >> 4) * 8 + (patternOffset & 7)];
            const auto attributeAddress = static_cast<std::uint16_t>(0x2000 + table + 0x3c0 +
                (tileY / 4) * 8 + tileX / 4);
            const auto attribute = nametable_[mirrorNametable(attributeAddress)];
            const auto shift = ((tileY & 2) << 1) | (tileX & 2);
            const auto tilePalette = static_cast<std::uint8_t>(((attribute >> shift) & 3) * 4);
            const int firstPixel = worldX & 7;
            const int count = std::min(8 - firstPixel, Width - x);
            if (firstPixel == 0 && count == 8) {
                const auto paletteGroup = tilePalette >> 2;
                const auto low = static_cast<std::uint8_t>(decodedRow);
                const auto high = static_cast<std::uint8_t>(decodedRow >> 8);
                const auto& lowColors = backgroundPixelColors_[paletteGroup][low];
                const auto& highColors = backgroundPixelColors_[paletteGroup][high];
                auto* target = output + y * Width + x;
                target[0] = lowColors[0]; target[1] = lowColors[1];
                target[2] = lowColors[2]; target[3] = lowColors[3];
                target[4] = highColors[0]; target[5] = highColors[1];
                target[6] = highColors[2]; target[7] = highColors[3];
                if (showSprites) {
                    const auto opaque = static_cast<std::uint8_t>(
                        backgroundOpaqueMasks_[paletteGroup][low] |
                        (backgroundOpaqueMasks_[paletteGroup][high] << 4));
                    const auto word = x >> 6;
                    const auto bit = x & 63;
                    opaqueBackground[word] |= static_cast<std::uint64_t>(opaque) << bit;
                    if (bit > 56)
                        opaqueBackground[word + 1] |= static_cast<std::uint64_t>(opaque) >> (64 - bit);
                }
            } else {
                for (int offset = 0; offset < count; ++offset) {
                    const auto pixel = static_cast<std::uint8_t>(
                        (decodedRow >> ((firstPixel + offset) * 2)) & 3);
                    const auto paletteIndex = static_cast<std::uint8_t>(pixel == 0 ? 0 : tilePalette + pixel);
                    const int screenX = x + offset;
                    const auto position = y * Width + screenX;
                    if (showSprites && pixel != 0)
                        opaqueBackground[screenX >> 6] |= std::uint64_t{1} << (screenX & 63);
                    output[position] = paletteColors_[paletteIndex];
                }
            }
            x += count;
        }
    }

    if (showSprites) {
        const int spriteHeight = (control_ & 0x20) ? 16 : 8;
        std::uint64_t spriteOwners[4]{};
        int spriteCount = 0;
        auto candidates = onScreenSprites_;
        while (candidates) {
            const int sprite = __builtin_ctzll(candidates);
            candidates &= ~(std::uint64_t{1} << sprite);
            const auto base = sprite * 4;
            const int top = (oam_[base] + 1) & 0xff;
            if (y < top || y >= top + spriteHeight) continue;
            ++spriteCount;
            if (spriteCount > 8) {
                status_ |= 0x20;
                break;
            }
            const int row = y - top;
            const auto tile = oam_[base + 1];
            const auto attributes = oam_[base + 2];
            const int left = oam_[base + 3];
            const bool flipX = (attributes & 0x40) != 0;
            const bool flipY = (attributes & 0x80) != 0;
            const int sourceY = flipY ? spriteHeight - 1 - row : row;
            std::uint16_t patternAddress;
            if (spriteHeight == 16) {
                patternAddress = static_cast<std::uint16_t>((tile & 1) * 0x1000 +
                    (tile & 0xfe) * 16 + (sourceY / 8) * 16 + (sourceY & 7));
            } else {
                patternAddress = static_cast<std::uint16_t>(((control_ & 8) ? 0x1000 : 0) + tile * 16 + sourceY);
            }
            const auto patternSlot = static_cast<std::size_t>(patternAddress >> 10);
            const auto patternOffset = static_cast<std::size_t>(patternAddress) & 0x03ff;
            const auto decodedRow = decodedChrRows_[patternSlot * 512 +
                (patternOffset >> 4) * 8 + (patternOffset & 7)];
            for (int column = 0; column < 8; ++column) {
                const int screenX = left + column;
                if (screenX < 0 || screenX >= Width || (screenX < 8 && !(mask_ & 0x04))) continue;
                const int sourceColumn = flipX ? 7 - column : column;
                const auto color = static_cast<std::uint8_t>((decodedRow >> (sourceColumn * 2)) & 3);
                if (color == 0) continue;
                const auto position = y * Width + screenX;
                const auto ownerMask = std::uint64_t{1} << (screenX & 63);
                auto& owners = spriteOwners[screenX >> 6];
                if (owners & ownerMask) continue;
                owners |= ownerMask;
                if ((attributes & 0x20) && (opaqueBackground[screenX >> 6] & ownerMask)) continue;
                const auto spritePalette = static_cast<std::uint8_t>(0x10 + (attributes & 3) * 4 + color);
                output[position] = paletteColors_[spritePalette];
            }
        }
    }

#ifdef PICO_ON_DEVICE
    renderTimeUs_ += time_us_32() - renderStartUs;
#endif
}

void Ppu::updatePaletteColors() {
    for (std::size_t index = 0; index < paletteColors_.size(); ++index) {
        auto paletteIndex = static_cast<std::uint8_t>(index);
        if ((paletteIndex & 0x13) == 0x10) paletteIndex &= 0x0f;
        const auto color = colors[palette_[paletteIndex] & 0x3f];
        paletteColors_[index] = pioPixelEncoding_ ? reversePixelBits(color) : color;
    }
    for (std::size_t paletteGroup = 0; paletteGroup < 4; ++paletteGroup) {
        for (std::size_t encoded = 0; encoded < 256; ++encoded) {
            std::uint8_t opaque = 0;
            for (std::size_t pixelIndex = 0; pixelIndex < 4; ++pixelIndex) {
                const auto pixel = static_cast<std::uint8_t>((encoded >> (pixelIndex * 2)) & 3);
                const auto paletteIndex = pixel == 0 ? 0 : paletteGroup * 4 + pixel;
                backgroundPixelColors_[paletteGroup][encoded][pixelIndex] = paletteColors_[paletteIndex];
                if (pixel != 0) opaque |= static_cast<std::uint8_t>(1u << pixelIndex);
            }
            backgroundOpaqueMasks_[paletteGroup][encoded] = opaque;
        }
    }
}

void Ppu::setCartridge(Cartridge* cartridge) { waitForRender(); cartridge_ = cartridge; }