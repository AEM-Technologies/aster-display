#include "monitor_options.hpp"

#include <bit>
#include <thread>

namespace aster {
namespace {
using namespace std::chrono_literals;

constexpr std::array<unsigned int, optionCount> features{
    codes[0], codes[1], 0x62, 0x8d, 0x60, 0xe2a020, 0xf8e15b, 0xf8e15a, 0xf8e156,
    0xf8e160, 0xf8e161, 0xf8e162, 0xf8e166, 0xf8e167, 0xf8e168
};
constexpr std::array<DWORD, optionCount> maximums{100, 100, 100, 2, 0x12, 4, 4, 2, 1, 3, 14, 4, 100, 100, 100};
constexpr BYTE ddcAddress = 0x6e;

// Version 3 of the public NVIDIA NV_I2C_INFO ABI. The driver supplies the entry points.
struct I2cTransfer {
    unsigned int version, displayMask;
    BYTE ddcPort, address;
    BYTE* registerAddress;
    unsigned int registerSize;
    BYTE* buffer;
    unsigned int size, legacySpeed, speedKhz;
    BYTE port;
    unsigned int usePort;
};
static_assert(sizeof(I2cTransfer) == 64);

BYTE checksum(std::span<const BYTE> data, BYTE seed) {
    for (const auto byte : data)
        seed ^= byte;
    return seed;
}

template<class Function>
Function entry(void* (__cdecl* query)(unsigned int), unsigned int id) {
    return reinterpret_cast<Function>(query(id));
}

}

bool validOption(size_t option, DWORD value) {
    switch (option) {
    case mute: return value == 1 || value == 2;
    case input: return value >= 0x0f && value <= 0x12;
    case gamut: return value == 0 || value == 2 || value == 4;
    default: return option < optionCount && value <= maximums[option];
    }
}

MonitorOptions::~MonitorOptions() { close(); }

void MonitorOptions::close() {
    unbind();
    if (query_) {
        if (const auto unload = entry<int (__cdecl*)()>(query_, 0xd22bdd7e))
            unload();
        query_ = nullptr;
    }
    if (library_) {
        FreeLibrary(library_);
        library_ = nullptr;
    }
}

DWORD MonitorOptions::openDriver() {
    if (query_)
        return ERROR_SUCCESS;
    if (!library_)
        library_ = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library_)
        return ERROR_NOT_SUPPORTED;
    const auto query = reinterpret_cast<Query>(GetProcAddress(library_, "nvapi_QueryInterface"));
    if (!query)
        return ERROR_NOT_SUPPORTED;
    const auto initialize = entry<int (__cdecl*)()>(query, 0x0150e828);
    if (!initialize || initialize() != 0)
        return ERROR_NOT_SUPPORTED;
    query_ = query;
    return ERROR_SUCCESS;
}

DWORD MonitorOptions::bind(const Target& target) {
    unbind();
    if (const auto error = openDriver())
        return error;

    // Resolve the exact active Win32 display name. Never probe other GPU outputs.
    MONITORINFOEXA info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoA(target.logical, &info))
        return ERROR_NOT_FOUND;
    const auto findDisplay = entry<int (__cdecl*)(const char*, void**)>(query_, 0x35c29134);
    const auto getOutput = entry<int (__cdecl*)(void*, unsigned int*)>(query_, 0xd995937e);
    const auto getGpus = entry<int (__cdecl*)(void*, void**, unsigned int*)>(query_, 0x34ef9506);
    void* display{};
    std::array<void*, 64> gpus{};
    unsigned int count{};
    if (!findDisplay || !getOutput || !getGpus || findDisplay(info.szDevice, &display) ||
        getOutput(display, &output_) || !std::has_single_bit(output_) ||
        getGpus(display, gpus.data(), &count) || count != 1 || !gpus[0])
        return ERROR_NOT_SUPPORTED;
    gpu_ = gpus[0];
    return ERROR_SUCCESS;
}

int MonitorOptions::transfer(bool reading, std::span<BYTE> data) {
    const auto exchange = entry<int (__cdecl*)(void*, I2cTransfer*)>(query_, reading ? 0x2fde12c5 : 0xe812eb07);
    if (!exchange)
        return -1;
    I2cTransfer packet{0x30000u | sizeof(I2cTransfer), output_, 1, ddcAddress,
                       nullptr, 0, data.data(), static_cast<unsigned int>(data.size()), 0xffffffffu, 0, 0, 0};
    return exchange(gpu_, &packet);
}

DWORD MonitorOptions::send(BYTE operation, unsigned int feature, DWORD value) {
    const size_t size = operation == 1 ? 7 : 9;
    std::array<BYTE, 9> request{0x51, static_cast<BYTE>(0x80 + size - 3), operation,
        static_cast<BYTE>(feature >> 16), static_cast<BYTE>(feature >> 8), static_cast<BYTE>(feature),
        static_cast<BYTE>(value >> 8), static_cast<BYTE>(value), 0};
    request[size - 1] = checksum(std::span(request).first(size - 1), ddcAddress);
    return transfer(false, std::span(request).first(size)) == 0 ? ERROR_SUCCESS : ERROR_WRITE_FAULT;
}

Reading MonitorOptions::read(HANDLE monitor, size_t option) {
    const auto feature = features[option];
    if (feature <= 0xff) {
        auto value = readVcp(monitor, static_cast<BYTE>(feature), sliderOption(option));
        if (!sliderOption(option) && value.ok())
            value.maximum = maximums[option];
        return value;
    }
    if (!gpu_)
        return {0, 0, ERROR_NOT_SUPPORTED};

    if (const auto error = send(1, feature))
        return {0, 0, error};
    std::this_thread::sleep_for(64ms);
    std::array<BYTE, 11> reply{};
    const auto status = transfer(true, reply);
    const auto value = static_cast<DWORD>((reply[8] << 8) | reply[9]);
    const auto maximum = static_cast<DWORD>((reply[6] << 8) | reply[7]);
    if (status || reply[0] != ddcAddress || reply[1] != 0x88 || reply[2] != 0x02 ||
        reply[3] != 0 || reply[4] != static_cast<BYTE>(feature >> 16) || reply[5] != static_cast<BYTE>(feature) ||
        checksum(reply, 0x50) != 0 || value > maximum)
        return {0, 0, ERROR_INVALID_DATA};
    // Leave the bus idle between the last reply and the next VCP command.
    std::this_thread::sleep_for(45ms);
    return {value, maximum, ERROR_SUCCESS};
}

DWORD MonitorOptions::write(HANDLE monitor, size_t option, DWORD value) {
    if (!validOption(option, value))
        return ERROR_INVALID_PARAMETER;
    const auto feature = features[option];
    if (feature <= 0xff)
        return writeVcp(monitor, static_cast<BYTE>(feature), value);
    if (!gpu_)
        return ERROR_NOT_SUPPORTED;
    const DWORD error = send(3, feature, value);
    if (!error)
        std::this_thread::sleep_for(180ms);
    return error;
}

}
