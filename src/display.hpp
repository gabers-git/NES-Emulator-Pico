#pragma once

#include <cstdint>

struct DisplayPresentMetrics {
    std::uint32_t transferUs = 0;
    std::uint32_t waitUs = 0;
};

class St7789Display {
public:
    void init();
    std::uint32_t pixelClockHz() const;
    std::uint32_t startPresent(const std::uint16_t* nesFrame);
    DisplayPresentMetrics finishPresent();
    void showNoRom();

private:
    std::uint8_t line_[320 * 2]{};
    int dmaChannel_ = -1;
    int pioStateMachine_ = -1;
    int pioProgramOffset_ = -1;
    float pioClockDivider_ = 1.2f;
    bool transferActive_ = false;
    std::uint32_t spiFrequencyHz_ = 0;
    std::uint32_t pixelClockHz_ = 0;
    std::uint32_t transferStartUs_ = 0;
    void command(std::uint8_t value, const std::uint8_t* data = nullptr, int length = 0);
    void setWindow(int left, int width);
};