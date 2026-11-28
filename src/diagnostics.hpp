#pragma once

#include "monitor.hpp"
#include <cstdio>
#include <mutex>
#include <share.h>

namespace aster {

class Journal {
public:
    Journal(const wchar_t* path, Clock::time_point start) : start_(start) {
        if (path)
            file_ = _wfsopen(path, L"w", _SH_DENYWR);
    }
    ~Journal() { if (file_) fclose(file_); }
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;

    void event(const char* label, Clock::time_point since, int setting = -1,
               DWORD value = 0, DWORD error = 0) {
        if (!file_)
            return;
        const auto now = Clock::now();
        std::lock_guard lock(mutex_);
        std::fprintf(file_, "%.3f %s %.3f %d %lu 0x%08lX\n",
            elapsed(now, start_), label, elapsed(now, since), setting, value, error);
        std::fflush(file_);
    }

private:
    static double elapsed(Clock::time_point end, Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    FILE* file_{};
    Clock::time_point start_;
    std::mutex mutex_;
};

}
