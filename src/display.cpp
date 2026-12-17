#include "display.hpp"

#include "config.h"

#include "hardware/dma.h"
#include "hardware/gpio.h"
#ifdef NES_USE_PIO_DISPLAY
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "display.pio.h"
#endif
#include "hardware/spi.h"
#include "pico/stdlib.h"

#include <initializer_list>

namespace {
constexpr std::uint16_t Black = 0x0000;
constexpr std::uint16_t White = 0xffff;
constexpr int ScreenWidth = 320;
constexpr int ScreenHeight = 240;
constexpr int ImageLeft = (ScreenWidth - 256) / 2;

const std::uint8_t* glyph(char character) {
    static constexpr std::uint8_t n[] = {0x7f, 0x04, 0x08, 0x10, 0x7f};
    static constexpr std::uint8_t o[] = {0x3e, 0x41, 0x41, 0x41, 0x3e};
    static constexpr std::uint8_t r[] = {0x7f, 0x09, 0x19, 0x29, 0x46};
    static constexpr std::uint8_t m[] = {0x7f, 0x02, 0x0c, 0x02, 0x7f};
    switch (character) {
    case 'N': return n;
    case 'O': return o;
    case 'R': return r;
    case 'M': return m;
    default: return nullptr;
    }
}
}

void St7789Display::command(std::uint8_t value, const std::uint8_t* data, int length) {
    gpio_put(NES_TFT_CS_PIN, 0);
    gpio_put(NES_TFT_DC_PIN, 0);
    spi_write_blocking(NES_TFT_SPI, &value, 1);
    if (data && length > 0) {
        gpio_put(NES_TFT_DC_PIN, 1);
        spi_write_blocking(NES_TFT_SPI, data, length);
    }
    gpio_put(NES_TFT_CS_PIN, 1);
}

void St7789Display::setWindow(int left, int width) {
    const auto x0 = static_cast<std::uint16_t>(NES_TFT_X_OFFSET + left);
    const auto x1 = static_cast<std::uint16_t>(NES_TFT_X_OFFSET + left + width - 1);
    const auto y0 = static_cast<std::uint16_t>(NES_TFT_Y_OFFSET);
    const auto y1 = static_cast<std::uint16_t>(NES_TFT_Y_OFFSET + ScreenHeight - 1);
    const std::uint8_t columns[] = {static_cast<std::uint8_t>(x0 >> 8), static_cast<std::uint8_t>(x0),
        static_cast<std::uint8_t>(x1 >> 8), static_cast<std::uint8_t>(x1)};
    const std::uint8_t rows[] = {static_cast<std::uint8_t>(y0 >> 8), static_cast<std::uint8_t>(y0),
        static_cast<std::uint8_t>(y1 >> 8), static_cast<std::uint8_t>(y1)};
    command(0x2a, columns, sizeof(columns));
    command(0x2b, rows, sizeof(rows));
}

void St7789Display::init() {
    spiFrequencyHz_ = spi_init(NES_TFT_SPI, NES_TFT_SPI_HZ);
    spi_set_format(NES_TFT_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    dmaChannel_ = dma_claim_unused_channel(true);
#ifdef NES_USE_PIO_DISPLAY
    pioStateMachine_ = pio_claim_unused_sm(pio0, true);
    pioProgramOffset_ = pio_add_program(pio0, &st7789_rgb565_program);
    const auto systemClockHz = clock_get_hz(clk_sys);
    pioClockDivider_ = static_cast<float>(systemClockHz) / (2.0f * NES_TFT_PIO_PIXEL_HZ);
    pixelClockHz_ = static_cast<std::uint32_t>(systemClockHz / (2.0f * pioClockDivider_));
#else
    pixelClockHz_ = spiFrequencyHz_;
#endif
    gpio_set_function(NES_TFT_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(NES_TFT_MOSI_PIN, GPIO_FUNC_SPI);
    for (const auto pin : {NES_TFT_CS_PIN, NES_TFT_DC_PIN, NES_TFT_RESET_PIN}) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_OUT);
        gpio_put(pin, 1);
    }

    gpio_put(NES_TFT_RESET_PIN, 0);
    sleep_ms(20);
    gpio_put(NES_TFT_RESET_PIN, 1);
    sleep_ms(120);
    command(0x01);
    sleep_ms(150);
    command(0x11);
    sleep_ms(120);
    const std::uint8_t pixelFormat = 0x55;
    const std::uint8_t orientation = static_cast<std::uint8_t>(0x60 | (NES_TFT_BGR ? 0x08 : 0));
    command(0x3a, &pixelFormat, 1);
    command(0x36, &orientation, 1);
    command(0x21);
    command(0x13);
    setWindow(0, ScreenWidth);
    command(0x29);
    for (int x = 0; x < ScreenWidth * 2; ++x) line_[x] = 0;
    const std::uint8_t memoryWrite = 0x2c;
    gpio_put(NES_TFT_CS_PIN, 0);
    gpio_put(NES_TFT_DC_PIN, 0);
    spi_write_blocking(NES_TFT_SPI, &memoryWrite, 1);
    for (int y = 0; y < ScreenHeight; ++y) {
        gpio_put(NES_TFT_DC_PIN, 1);
        spi_write_blocking(NES_TFT_SPI, line_, sizeof(line_));
    }
    gpio_put(NES_TFT_CS_PIN, 1);
    sleep_ms(20);
}

std::uint32_t St7789Display::pixelClockHz() const { return pixelClockHz_; }

std::uint32_t St7789Display::startPresent(const std::uint16_t* nesFrame) {
    if (transferActive_) finishPresent();
    const auto prepareStartUs = time_us_32();
    setWindow(ImageLeft, 256);
    const std::uint8_t memoryWrite = 0x2c;
    gpio_put(NES_TFT_CS_PIN, 0);
    gpio_put(NES_TFT_DC_PIN, 0);
    spi_write_blocking(NES_TFT_SPI, &memoryWrite, 1);
    while (spi_is_busy(NES_TFT_SPI)) tight_loop_contents();

    gpio_put(NES_TFT_DC_PIN, 1);

#ifdef NES_USE_PIO_DISPLAY
    pio_gpio_init(pio0, NES_TFT_SCK_PIN);
    pio_gpio_init(pio0, NES_TFT_MOSI_PIN);
    pio_sm_config pioConfig = st7789_rgb565_program_get_default_config(
        static_cast<uint>(pioProgramOffset_));
    sm_config_set_sideset_pins(&pioConfig, NES_TFT_SCK_PIN);
    sm_config_set_out_pins(&pioConfig, NES_TFT_MOSI_PIN, 1);
    sm_config_set_clkdiv(&pioConfig, pioClockDivider_);
    sm_config_set_out_shift(&pioConfig, true, true, 16);
    pio_sm_set_consecutive_pindirs(pio0, static_cast<uint>(pioStateMachine_), NES_TFT_SCK_PIN, 1, true);
    pio_sm_set_consecutive_pindirs(pio0, static_cast<uint>(pioStateMachine_), NES_TFT_MOSI_PIN, 1, true);
    pio_sm_init(pio0, static_cast<uint>(pioStateMachine_), static_cast<uint>(pioProgramOffset_), &pioConfig);
    pio_sm_set_enabled(pio0, static_cast<uint>(pioStateMachine_), true);
#else
    spi_set_format(NES_TFT_SPI, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
#endif

    auto dmaConfig = dma_channel_get_default_config(static_cast<uint>(dmaChannel_));
    channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_16);
    channel_config_set_read_increment(&dmaConfig, true);
    channel_config_set_write_increment(&dmaConfig, false);
#ifdef NES_USE_PIO_DISPLAY
    channel_config_set_dreq(&dmaConfig, pio_get_dreq(pio0, static_cast<uint>(pioStateMachine_), true));
#else
    channel_config_set_dreq(&dmaConfig, spi_get_dreq(NES_TFT_SPI, true));
#endif
    transferStartUs_ = time_us_32();
#ifdef NES_USE_PIO_DISPLAY
    dma_channel_configure(static_cast<uint>(dmaChannel_), &dmaConfig,
        &pio0->txf[pioStateMachine_], nesFrame, 256 * ScreenHeight, true);
#else
    dma_channel_configure(static_cast<uint>(dmaChannel_), &dmaConfig,
        &spi_get_hw(NES_TFT_SPI)->dr, nesFrame, 256 * ScreenHeight, true);
#endif
    transferActive_ = true;
    return transferStartUs_ - prepareStartUs;
}

DisplayPresentMetrics St7789Display::finishPresent() {
    if (!transferActive_) return {};
    const auto waitStartUs = time_us_32();
    dma_channel_wait_for_finish_blocking(static_cast<uint>(dmaChannel_));
#ifdef NES_USE_PIO_DISPLAY
    while (pio_sm_get_pc(pio0, static_cast<uint>(pioStateMachine_)) !=
            static_cast<uint>(pioProgramOffset_) ||
        !pio_sm_is_tx_fifo_empty(pio0, static_cast<uint>(pioStateMachine_))) tight_loop_contents();
#else
    while (spi_is_busy(NES_TFT_SPI)) tight_loop_contents();
#endif
    const auto finishedUs = time_us_32();
    gpio_put(NES_TFT_CS_PIN, 1);
#ifdef NES_USE_PIO_DISPLAY
    pio_sm_set_enabled(pio0, static_cast<uint>(pioStateMachine_), false);
    gpio_set_function(NES_TFT_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(NES_TFT_MOSI_PIN, GPIO_FUNC_SPI);
#else
    spi_set_format(NES_TFT_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
#endif
    transferActive_ = false;
    return {finishedUs - transferStartUs_, finishedUs - waitStartUs};
}

void St7789Display::showNoRom() {
    static constexpr char message[] = "NO ROM";
    constexpr int textWidth = 6 * 6;
    constexpr int textLeft = (ScreenWidth - textWidth) / 2;
    constexpr int textTop = (ScreenHeight - 7) / 2;
    setWindow(0, ScreenWidth);
    const std::uint8_t memoryWrite = 0x2c;
    gpio_put(NES_TFT_CS_PIN, 0);
    gpio_put(NES_TFT_DC_PIN, 0);
    spi_write_blocking(NES_TFT_SPI, &memoryWrite, 1);
    for (int y = 0; y < ScreenHeight; ++y) {
        for (int x = 0; x < ScreenWidth; ++x) {
            bool lit = false;
            const int charIndex = (x - textLeft) / 6;
            const int charColumn = (x - textLeft) % 6;
            const int glyphRow = y - textTop;
            if (x >= textLeft && charIndex >= 0 && charIndex < 6 && charColumn < 5 && glyphRow >= 0 && glyphRow < 7) {
                const auto* columns = glyph(message[charIndex]);
                lit = columns && ((columns[charColumn] >> glyphRow) & 1);
            }
            const auto color = lit ? White : Black;
            line_[x * 2] = static_cast<std::uint8_t>(color >> 8);
            line_[x * 2 + 1] = static_cast<std::uint8_t>(color);
        }
        gpio_put(NES_TFT_DC_PIN, 1);
        spi_write_blocking(NES_TFT_SPI, line_, sizeof(line_));
    }
    gpio_put(NES_TFT_CS_PIN, 1);
}