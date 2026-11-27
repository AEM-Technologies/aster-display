#pragma once

#include <windows.h>
#include <array>
#include <chrono>
#include <optional>
#include <string>

namespace aster {

using Clock = std::chrono::steady_clock;
enum class Hdr { unknown, off, on };

inline constexpr std::array<BYTE, 2> codes{0x10, 0x12};
inline constexpr std::array names{L"Brightness", L"Contrast"};

struct Target {
    HMONITOR logical{};
    std::wstring path;
    LUID adapter{};
    UINT32 id{};
    DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY connection{};
};

struct Detection {
    std::optional<Target> target;
    DWORD error{};
};

struct HdrSettings {
    Hdr active{Hdr::unknown};
    std::optional<bool> enabled;
    bool supported{};
    bool operator==(const HdrSettings&) const = default;
};

Detection detect();
HdrSettings hdrSettings(const Target& target);
inline Hdr hdrState(const Target& target) { return hdrSettings(target).active; }
DWORD setWindowsHdr(const Target& target, bool enabled);

class Monitor {
public:
    Monitor() = default;
    ~Monitor();
    Monitor(const Monitor&) = delete;
    Monitor& operator=(const Monitor&) = delete;
    DWORD open(const Target& target);
    void close();
    HANDLE handle() const { return handle_; }

private:
    HANDLE handle_{};
};

struct Reading {
    DWORD value{};
    DWORD maximum{};
    DWORD error{};
    bool ok() const { return error == ERROR_SUCCESS; }
};

Reading readVcp(HANDLE monitor, BYTE code, bool continuous);
DWORD writeVcp(HANDLE monitor, BYTE code, DWORD value);
Reading read(HANDLE monitor, size_t setting);
DWORD write(HANDLE monitor, size_t setting, DWORD value);

}
