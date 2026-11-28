#pragma once

#include "monitor.hpp"

#include <span>

namespace aster {

enum Option : size_t {
    brightness, contrast, volume, mute, input, gamut, refreshCounter, dialPoint, usbCharge,
    lightLevel, lightEffect, lightPattern, lightRed, lightGreen, lightBlue, optionCount
};

constexpr size_t profileOptionCount = codes.size();
constexpr bool sliderOption(size_t option) { return option <= volume || option >= lightRed; }

class MonitorOptions {
public:
    MonitorOptions() = default;
    ~MonitorOptions();
    MonitorOptions(const MonitorOptions&) = delete;
    MonitorOptions& operator=(const MonitorOptions&) = delete;

    DWORD bind(const Target& target);
    void unbind() { gpu_ = nullptr; }
    void close();
    Reading read(HANDLE monitor, size_t option);
    DWORD write(HANDLE monitor, size_t option, DWORD value);

private:
    using Query = void* (__cdecl*)(unsigned int);
    int transfer(bool read, std::span<BYTE> data);
    DWORD openDriver();
    DWORD send(BYTE operation, unsigned int feature, DWORD value = 0);

    HMODULE library_{};
    Query query_{};
    void* gpu_{};
    unsigned int output_{};
};

bool validOption(size_t option, DWORD value);

}
