#include "blue_filter.hpp"

#include <algorithm>
#include <iterator>

namespace aster {
namespace {

constexpr BYTE colorPreset = 0x14, blueGain = 0x1a;
constexpr DWORD userPreset = 0x0b, unknownGain = MAXDWORD;
constexpr wchar_t key[] = L"Software\\AsterEcran";
constexpr wchar_t valueName[] = L"CouleurAvantFiltre";

struct SavedColor {
    DWORD version{1};
    DWORD preset{};
    DWORD originalBlue{unknownGain};
    DWORD filteredBlue{unknownGain};
    wchar_t monitorPath[128]{};
};

struct Backup {
    std::optional<SavedColor> value;
    DWORD error{};
};

bool supportedPreset(DWORD preset) {
    return preset == 0x05 || preset == 0x06 || preset == 0x08 || preset == userPreset;
}

Backup load(const Target& target) {
    SavedColor value{};
    DWORD length = sizeof(value);
    const auto result = RegGetValueW(HKEY_CURRENT_USER, key, valueName,
        RRF_RT_REG_BINARY, nullptr, &value, &length);
    if (result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND)
        return {};
    if (result != ERROR_SUCCESS)
        return {{}, static_cast<DWORD>(result)};
    if (length != sizeof(value) || value.version != 1 || !supportedPreset(value.preset) ||
        value.monitorPath[std::size(value.monitorPath) - 1] != L'\0')
        return {{}, ERROR_INVALID_DATA};
    if (target.path != value.monitorPath)
        return {{}, ERROR_NOT_SAME_DEVICE};
    if (value.originalBlue == unknownGain && value.filteredBlue == unknownGain)
        return {value};
    if (value.originalBlue > 100 || value.filteredBlue >= value.originalBlue)
        return {{}, ERROR_INVALID_DATA};
    return {value};
}

DWORD save(const SavedColor& value) {
    return static_cast<DWORD>(RegSetKeyValueW(HKEY_CURRENT_USER, key, valueName,
        REG_BINARY, &value, sizeof(value)));
}

DWORD clear() {
    const auto result = RegDeleteKeyValueW(HKEY_CURRENT_USER, key, valueName);
    return result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND ?
        ERROR_SUCCESS : static_cast<DWORD>(result);
}

DWORD change(HANDLE monitor, BYTE code, DWORD value, const std::function<bool()>& stillWritable) {
    if (!stillWritable())
        return ERROR_OPERATION_ABORTED;
    if (const DWORD error = writeVcp(monitor, code, value))
        return error;
    if (!stillWritable())
        return ERROR_OPERATION_ABORTED;
    const auto actual = readVcp(monitor, code, code == blueGain);
    return !actual.ok() ? actual.error : actual.value == value ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}

DWORD restore(HANDLE monitor, const SavedColor& value, const std::function<bool()>& stillWritable) {
    if (!stillWritable())
        return ERROR_OPERATION_ABORTED;
    const auto preset = readVcp(monitor, colorPreset, false);
    if (!preset.ok())
        return preset.error;
    DWORD current = preset.value;
    if (value.originalBlue != unknownGain) {
        if (current != userPreset) {
            if (const auto error = change(monitor, colorPreset, userPreset, stillWritable))
                return error;
            current = userPreset;
        }
        if (const auto error = change(monitor, blueGain, value.originalBlue, stillWritable))
            return error;
    }
    if (current != value.preset) {
        if (const auto error = change(monitor, colorPreset, value.preset, stillWritable))
            return error;
    }
    return clear();
}

DWORD enableFilter(HANDLE monitor, SavedColor& saved, const std::function<bool()>& stillWritable) {
    if (saved.preset != userPreset) {
        if (const auto error = change(monitor, colorPreset, userPreset, stillWritable))
            return error;
    }
    if (!stillWritable())
        return ERROR_OPERATION_ABORTED;
    const auto blue = readVcp(monitor, blueGain, true);
    if (!blue.ok())
        return blue.error;
    if (!blue.value || blue.maximum != 100)
        return ERROR_NOT_SUPPORTED;
    SavedColor armed = saved;
    armed.originalBlue = blue.value;
    armed.filteredBlue = blue.value * 4 / 5;
    if (const auto error = save(armed))
        return error;
    saved = armed;
    return change(monitor, blueGain, saved.filteredBlue, stillWritable);
}

}

BlueStatus blueStatus(const Target& target, HANDLE monitor) {
    const auto backup = load(target);
    if (backup.error)
        return {Blue::unavailable, backup.error};
    if (!backup.value)
        return {Blue::off};
    if (backup.value->originalBlue == unknownGain)
        return {Blue::restore};

    const auto preset = readVcp(monitor, colorPreset, false);
    if (!preset.ok() || preset.value != userPreset)
        return {Blue::restore, preset.error};
    const auto blue = readVcp(monitor, blueGain, true);
    return {blue.ok() && blue.value == backup.value->filteredBlue ? Blue::on : Blue::restore, blue.error};
}

DWORD setBlue(const Target& target, HANDLE monitor, bool enable,
              const std::function<bool()>& stillWritable) {
    const auto backup = load(target);
    if (backup.error)
        return backup.error;
    if (!enable)
        return backup.value ? restore(monitor, *backup.value, stillWritable) : ERROR_SUCCESS;
    if (backup.value)
        return ERROR_BUSY;
    if (!stillWritable())
        return ERROR_OPERATION_ABORTED;
    const auto preset = readVcp(monitor, colorPreset, false);
    if (!preset.ok())
        return preset.error;
    if (!supportedPreset(preset.value) || target.path.empty() || target.path.size() >= std::size(SavedColor{}.monitorPath))
        return ERROR_NOT_SUPPORTED;

    SavedColor saved{};
    saved.preset = preset.value;
    std::copy(target.path.begin(), target.path.end(), saved.monitorPath);
    if (const auto error = save(saved))
        return error;
    if (const auto error = enableFilter(monitor, saved, stillWritable)) {
        restore(monitor, saved, stillWritable);
        return error;
    }
    return ERROR_SUCCESS;
}

}
