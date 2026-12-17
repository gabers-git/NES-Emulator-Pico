#include "config.h"
#include "display.hpp"
#include "nes.hpp"
#include "rom_data.hpp"

#include "hardware/gpio.h"
#if NES_SYS_CLOCK_KHZ > 150000
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#endif

#include "pico/stdio_usb.h"
#include "pico/stdlib.h"

#include <array>
#include <cstdio>
#include <iterator>

namespace {
constexpr int ButtonPins[] = {
    NES_BUTTON_A_PIN, NES_BUTTON_B_PIN, NES_BUTTON_SELECT_PIN, NES_BUTTON_START_PIN,
    NES_BUTTON_UP_PIN, NES_BUTTON_DOWN_PIN, NES_BUTTON_LEFT_PIN, NES_BUTTON_RIGHT_PIN
};
std::array<std::array<std::uint16_t, Ppu::Width * Ppu::Height>, 2> frameBuffers{};
Nes nes;

void initButtons() {
    for (const auto pin : ButtonPins) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }
}

std::uint8_t readButtons() {
    std::uint8_t state = 0;
    for (std::size_t index = 0; index < std::size(ButtonPins); ++index) {
        if (!gpio_get(ButtonPins[index])) state |= static_cast<std::uint8_t>(1u << index);
    }
    return state;
}
}

int main() {
    stdio_init_all();
#if NES_SYS_CLOCK_KHZ > 150000
    vreg_set_voltage(VREG_VOLTAGE_1_15);
    sleep_ms(10);
    set_sys_clock_khz(NES_SYS_CLOCK_KHZ, true);
#endif
    St7789Display display;
    display.init();
    initButtons();

    std::size_t romSize = 0;
    const auto* romData = embeddedRomData(romSize);
    if (!nes.loadRom(romData, romSize)) {
        std::printf("No supported mapper-0 or mapper-4 ROM embedded.\n");
        display.showNoRom();
        while (true) tight_loop_contents();
    }

#ifdef NES_USE_PIO_DISPLAY
    nes.setPioPixelEncoding(true);
#else
    nes.setPioPixelEncoding(false);
#endif
#ifdef NES_ENABLE_ASYNC_RENDERING
    nes.enableAsyncRendering();
#endif
    std::printf("Supported ROM loaded (%u bytes).\n", static_cast<unsigned>(romSize));
    std::uint32_t reportStart = time_us_32();
    std::uint32_t emulationTotal = 0;
    std::uint32_t ppuRenderTotal = 0;
    std::uint32_t prepareTotal = 0;
    std::uint32_t transferTotal = 0;
    std::uint32_t displayWaitTotal = 0;
    std::uint32_t frameTimeTotal = 0;
    std::uint32_t frameTimeMax = 0;
    std::uint32_t frameCount = 0;
    std::uint8_t currentBuffer = 0;
    nes.setFrameOutput(frameBuffers[currentBuffer].data());
    nes.runFrame(readButtons());
    nes.takePpuRenderTimeUs();
    display.startPresent(frameBuffers[currentBuffer].data());
    while (true) {
        const auto frameStart = time_us_32();
        const auto emulationStart = time_us_32();
        currentBuffer ^= 1;
        nes.setFrameOutput(frameBuffers[currentBuffer].data());
        nes.runFrame(readButtons());
        const auto ppuRenderUs = nes.takePpuRenderTimeUs();
        const auto emulationEnd = time_us_32();
        const auto displayMetrics = display.finishPresent();
        const auto prepareUs = display.startPresent(frameBuffers[currentBuffer].data());
        const auto frameEnd = time_us_32();
        const auto frameTimeUs = frameEnd - frameStart;

        emulationTotal += emulationEnd - emulationStart;
        ppuRenderTotal += ppuRenderUs;
        prepareTotal += prepareUs;
        transferTotal += displayMetrics.transferUs;
        displayWaitTotal += displayMetrics.waitUs;
        frameTimeTotal += frameTimeUs;
        if (frameTimeUs > frameTimeMax) frameTimeMax = frameTimeUs;
        ++frameCount;

        const auto elapsed = frameEnd - reportStart;
        if (elapsed >= 1000000) {
            if (stdio_usb_connected()) {
                const auto fpsTenths = static_cast<std::uint32_t>(
                    (static_cast<std::uint64_t>(frameCount) * 10000000) / elapsed);
                const auto averageFrameUs = frameTimeTotal / frameCount;
                std::printf("perf %lu.%lu fps | frame %lu.%lu/%lu.%lu ms avg/max"
                    " | emu %lu.%lu ms (ppu %lu.%lu) | prep %lu.%lu ms | transfer %lu.%lu ms"
                    " | wait %lu.%lu ms | pixel %lu.%lu MHz\n",
                    static_cast<unsigned long>(fpsTenths / 10),
                    static_cast<unsigned long>(fpsTenths % 10),
                    static_cast<unsigned long>(averageFrameUs / 1000),
                    static_cast<unsigned long>((averageFrameUs % 1000) / 100),
                    static_cast<unsigned long>(frameTimeMax / 1000),
                    static_cast<unsigned long>((frameTimeMax % 1000) / 100),
                    static_cast<unsigned long>(emulationTotal / frameCount / 1000),
                    static_cast<unsigned long>((emulationTotal / frameCount % 1000) / 100),
                    static_cast<unsigned long>(ppuRenderTotal / frameCount / 1000),
                    static_cast<unsigned long>((ppuRenderTotal / frameCount % 1000) / 100),
                    static_cast<unsigned long>(prepareTotal / frameCount / 1000),
                    static_cast<unsigned long>((prepareTotal / frameCount % 1000) / 100),
                    static_cast<unsigned long>(transferTotal / frameCount / 1000),
                    static_cast<unsigned long>((transferTotal / frameCount % 1000) / 100),
                    static_cast<unsigned long>(displayWaitTotal / frameCount / 1000),
                    static_cast<unsigned long>((displayWaitTotal / frameCount % 1000) / 100),
                    static_cast<unsigned long>(display.pixelClockHz() / 1000000),
                    static_cast<unsigned long>((display.pixelClockHz() / 100000) % 10));
            }
            reportStart = frameEnd;
            emulationTotal = ppuRenderTotal = prepareTotal = transferTotal = displayWaitTotal = 0;
            frameTimeTotal = frameTimeMax = frameCount = 0;
        }
    }
}