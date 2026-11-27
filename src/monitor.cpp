#include "monitor.hpp"

#include <physicalmonitorenumerationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <algorithm>
#include <cwctype>
#include <string_view>
#include <vector>

namespace aster {
namespace {

struct DisplaySearch {
    std::wstring_view source;
    HMONITOR result{};
};

BOOL CALLBACK findDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM parameter) {
    auto& search = *reinterpret_cast<DisplaySearch*>(parameter);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info) && info.szDevice == search.source) {
        search.result = monitor;
        return FALSE;
    }
    return TRUE;
}

template<class Packet>
Packet configPacket(DISPLAYCONFIG_DEVICE_INFO_TYPE type, LUID adapter, UINT32 id) {
    Packet packet{};
    packet.header = {type, sizeof(Packet), adapter, id};
    return packet;
}

DWORD apiError() {
    const auto error = GetLastError();
    return error ? error : ERROR_GEN_FAILURE;
}

}

Detection detect() {
    constexpr auto flags = QDC_ONLY_ACTIVE_PATHS;
    for (int attempt = 0; attempt < 3; ++attempt) {
        UINT32 pathsCount{}, modesCount{};
        auto result = GetDisplayConfigBufferSizes(flags, &pathsCount, &modesCount);
        if (result != ERROR_SUCCESS)
            return {{}, static_cast<DWORD>(result)};
        if (!pathsCount)
            return {{}, ERROR_NOT_FOUND};

        std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathsCount);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(modesCount);
        result = QueryDisplayConfig(flags, &pathsCount, paths.data(), &modesCount, modes.data(), nullptr);
        if (result == ERROR_INSUFFICIENT_BUFFER)
            continue;
        if (result != ERROR_SUCCESS)
            return {{}, static_cast<DWORD>(result)};
        paths.resize(pathsCount);

        std::optional<Target> found;
        for (const auto& path : paths) {
            const auto& sink = path.targetInfo;
            auto name = configPacket<DISPLAYCONFIG_TARGET_DEVICE_NAME>(
                DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sink.adapterId, sink.id);
            if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS)
                continue;

            // EDID PnP identifier for the verified AG276QZD2.
            std::wstring identity = name.monitorDevicePath;
            for (auto& character : identity)
                character = static_cast<wchar_t>(std::towupper(character));
            if (!identity.starts_with(L"\\\\?\\DISPLAY#AOCA610#"))
                continue;
            if (found)
                return {{}, ERROR_DUP_NAME};

            const auto& origin = path.sourceInfo;
            if (std::count_if(paths.begin(), paths.end(), [&](const auto& other) {
                    return other.sourceInfo.id == origin.id &&
                        other.sourceInfo.adapterId.HighPart == origin.adapterId.HighPart &&
                        other.sourceInfo.adapterId.LowPart == origin.adapterId.LowPart;
                }) != 1)
                return {{}, ERROR_DUP_NAME};

            auto source = configPacket<DISPLAYCONFIG_SOURCE_DEVICE_NAME>(
                DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, path.sourceInfo.adapterId, path.sourceInfo.id);
            result = DisplayConfigGetDeviceInfo(&source.header);
            if (result != ERROR_SUCCESS)
                return {{}, static_cast<DWORD>(result)};
            DisplaySearch search{source.viewGdiDeviceName};
            EnumDisplayMonitors(nullptr, nullptr, findDisplay, reinterpret_cast<LPARAM>(&search));
            if (!search.result)
                return {{}, ERROR_NOT_FOUND};
            found = Target{search.result, std::move(identity), sink.adapterId, sink.id, sink.outputTechnology};
        }
        return found ? Detection{std::move(found), ERROR_SUCCESS} : Detection{{}, ERROR_NOT_FOUND};
    }
    return {{}, ERROR_RETRY};
}

HdrSettings hdrSettings(const Target& target) {
    // The SDK 26100 definition, with a fallback for Windows versions that lack the query.
    auto current = configPacket<DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2>(
        DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2, target.adapter, target.id);
    if (DisplayConfigGetDeviceInfo(&current.header) == ERROR_SUCCESS) {
        const auto active = current.activeColorMode == DISPLAYCONFIG_ADVANCED_COLOR_MODE_HDR ? Hdr::on : Hdr::off;
        return {active, current.highDynamicRangeUserEnabled != 0, current.highDynamicRangeSupported != 0};
    }

    auto legacy = configPacket<DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO>(
        DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, target.adapter, target.id);
    if (DisplayConfigGetDeviceInfo(&legacy.header) != ERROR_SUCCESS || legacy.advancedColorEnabled)
        return {};
    return {Hdr::off, {}, false};
}

DWORD setWindowsHdr(const Target& target, bool enabled) {
    auto command = configPacket<DISPLAYCONFIG_SET_HDR_STATE>(
        DISPLAYCONFIG_DEVICE_INFO_SET_HDR_STATE, target.adapter, target.id);
    command.enableHdr = enabled;
    return static_cast<DWORD>(DisplayConfigSetDeviceInfo(&command.header));
}

Monitor::~Monitor() { close(); }

void Monitor::close() {
    if (handle_) {
        DestroyPhysicalMonitor(handle_);
        handle_ = nullptr;
    }
}

DWORD Monitor::open(const Target& target) {
    close();
    DWORD count{};
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(target.logical, &count))
        return apiError();
    // A cloned desktop can group several physical monitors behind one HMONITOR.
    if (count != 1)
        return count ? ERROR_DUP_NAME : ERROR_NOT_FOUND;
    PHYSICAL_MONITOR physical{};
    if (!GetPhysicalMonitorsFromHMONITOR(target.logical, 1, &physical))
        return apiError();
    handle_ = physical.hPhysicalMonitor;
    return ERROR_SUCCESS;
}

Reading readVcp(HANDLE monitor, BYTE code, bool continuous) {
    Reading result{};
    if (!GetVCPFeatureAndVCPFeatureReply(monitor, code, nullptr, &result.value,
                                         continuous ? &result.maximum : nullptr))
        result.error = apiError();
    else if (continuous && (!result.maximum || result.maximum > 0xffff || result.value > result.maximum))
        result.error = ERROR_INVALID_DATA;
    return result;
}

DWORD writeVcp(HANDLE monitor, BYTE code, DWORD value) {
    return SetVCPFeature(monitor, code, value) ? ERROR_SUCCESS : apiError();
}

Reading read(HANDLE monitor, size_t setting) {
    return readVcp(monitor, codes[setting], true);
}

DWORD write(HANDLE monitor, size_t setting, DWORD value) {
    return writeVcp(monitor, codes[setting], value);
}

}
