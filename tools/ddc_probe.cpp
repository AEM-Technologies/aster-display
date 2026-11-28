#include "monitor.hpp"
#include "option_text.hpp"

#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <iostream>
#include <string_view>
#include <thread>
#include <vector>

using namespace aster;
using namespace std::chrono_literals;

static double ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static void printError(DWORD error) {
    std::cout << " error=0x" << std::hex << error << std::dec;
}

static int probe(std::wstring_view mode) {
    auto start = Clock::now();
    const auto detection = detect();
    std::cout << "Detection " << ms(start) << " ms";
    printError(detection.error);
    std::cout << '\n';
    if (!detection.target)
        return 1;
    const auto& target = *detection.target;
    const auto hdr = hdrState(target);
    std::wcout << L"Display " << target.path << L" / connection " << target.connection << L" / HDR "
               << (hdr == Hdr::on ? L"active" : hdr == Hdr::off ? L"inactive" : L"unknown") << L'\n';

    Monitor monitor;
    start = Clock::now();
    const auto opened = monitor.open(target);
    std::cout << "Open physical monitor " << ms(start) << " ms";
    printError(opened);
    std::cout << '\n';
    if (opened)
        return 1;

    if (mode == L"--options") {
        MonitorOptions options;
        const auto driverError = options.bind(target);
        std::cout << "Extended DDC/CI transport";
        printError(driverError);
        std::cout << '\n';
        for (size_t i = profileOptionCount; i < optionCount; ++i) {
            start = Clock::now();
            const auto reading = options.read(monitor.handle(), i);
            std::wcout << ui::optionLabels[i].english;
            std::cout << ' ' << reading.value << '/' << reading.maximum << " read " << ms(start) << " ms";
            printError(reading.error);
            std::cout << '\n';
        }
        return 0;
    }

    if (mode == L"--capabilities") {
        DWORD length{};
        start = Clock::now();
        if (GetCapabilitiesStringLength(monitor.handle(), &length) && length && length <= 65536) {
            std::vector<char> capability(length + 1);
            if (CapabilitiesRequestAndCapabilitiesReply(monitor.handle(), capability.data(), length))
                std::cout << "MCCS " << ms(start) << " ms " << capability.data() << '\n';
            else
                printError(GetLastError());
        } else {
            printError(GetLastError());
        }
        DWORD capabilities{}, temperatures{};
        start = Clock::now();
        BOOL ok = GetMonitorCapabilities(monitor.handle(), &capabilities, &temperatures);
        const auto error = ok ? ERROR_SUCCESS : GetLastError();
        std::cout << "\nGetMonitorCapabilities " << ms(start) << " ms flags=0x"
                  << std::hex << capabilities << std::dec;
        printError(error);
        std::cout << '\n';
        using Getter = BOOL(WINAPI*)(HANDLE, LPDWORD, LPDWORD, LPDWORD);
        const std::array<Getter, 2> getters{GetMonitorBrightness, GetMonitorContrast};
        for (size_t i = 0; i < getters.size(); ++i) {
            DWORD low{}, value{}, high{};
            start = Clock::now();
            ok = getters[i](monitor.handle(), &low, &value, &high);
            const auto readError = ok ? ERROR_SUCCESS : GetLastError();
            std::cout << "High-level read " << i << " " << ms(start) << " ms "
                      << low << ' ' << value << ' ' << high;
            printError(readError);
            std::cout << '\n';
        }
    }

    int result = 0;
    for (size_t i = 0; i < codes.size(); ++i) {
        start = Clock::now();
        const auto original = read(monitor.handle(), i);
        std::cout << "VCP " << std::hex << static_cast<int>(codes[i]) << std::dec
                  << " read " << ms(start) << " ms "
                  << original.value << '/' << original.maximum;
        printError(original.error);
        std::cout << '\n';
        if (!original.ok()) {
            result = 1;
            continue;
        }
        if (mode != L"--test-and-restore")
            continue;
        if (hdr != Hdr::off) {
            std::cout << "The write test requires a confirmed SDR mode.\n";
            result = 1;
            continue;
        }

        const auto trial = original.value < original.maximum ? original.value + 1 : original.value - 1;
        auto verify = [&](DWORD value) {
            start = Clock::now();
            auto error = write(monitor.handle(), i, value);
            std::cout << "  write " << value << ' ' << ms(start) << " ms";
            printError(error);
            std::cout << '\n';
            const bool accepted = !error;
            for (int attempt = 0; attempt < 3; ++attempt) {
                start = Clock::now();
                const auto confirmed = read(monitor.handle(), i);
                std::cout << "  confirmation " << confirmed.value << ' ' << ms(start) << " ms";
                printError(confirmed.error);
                std::cout << '\n';
                if (confirmed.ok() && confirmed.value == value)
                    return accepted;
                std::this_thread::sleep_for(80ms);
            }
            return false;
        };
        const bool changed = verify(trial);
        const bool restored = verify(original.value);
        if (!changed || !restored)
            result = 1;
        if (!restored)
            break;
    }
    return result;
}

int wmain(int argc, wchar_t** argv) {
    const std::wstring_view mode = argc > 1 ? argv[1] : L"";
    if (argc > 2 || (!mode.empty() && mode != L"--capabilities" && mode != L"--test-and-restore" && mode != L"--options")) {
        std::cout << "DdcProbe [--capabilities | --test-and-restore | --options]\n";
        return 2;
    }
    int status{};
    std::thread worker([&] { status = probe(mode); });
    worker.join();
    return status;
}
