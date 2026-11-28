#pragma once

#include "diagnostics.hpp"
#include "blue_filter.hpp"
#include "monitor_options.hpp"
#include <condition_variable>
#include <cstdint>
#include <thread>

namespace aster {

inline constexpr UINT workerUpdate = WM_APP + 1;
enum class Screen { searching, ready, unplugged, asleep, hdr, hdrUnknown, unavailable, ambiguous };
enum class Result { none, confirmed, refused, different, unverified, blocked };
enum class Mode { hdr, blue };

struct Setting {
    std::optional<Reading> last;
    bool available{};
    DWORD readError{};
    uint64_t completed{};
    Result result{};
    DWORD writeError{};
};

struct Snapshot {
    Screen screen{Screen::searching};
    DWORD error{};
    bool reading{};
    uint64_t refreshed{};
    uint64_t connection{};
    HdrSettings hdr;
    BlueStatus blue;
    uint64_t modeCompleted{};
    DWORD modeError{};
    std::array<Setting, optionCount> settings{};
};

bool optionAvailable(const Snapshot& state, size_t option);
bool nativeGamut(const Snapshot& state);

class Worker {
public:
    Worker(HWND window, Journal& journal);
    ~Worker();
    void stop();
    uint64_t refresh(bool topology);
    uint64_t sleep(bool suspended);
    void submit(size_t setting, DWORD value, uint64_t revision);
    void submitMode(Mode mode, bool enabled, uint64_t revision, uint64_t connection);
    Snapshot snapshot();

private:
    struct Request {
        DWORD value;
        uint64_t revision;
        uint64_t generation;
        Clock::time_point due;
    };

    struct ModeRequest {
        Mode mode;
        bool enabled;
        uint64_t revision;
        uint64_t connection;
        uint64_t generation;
    };

    void run();
    void applyMode(const ModeRequest& request);
    DWORD changeHdr(bool enabled);
    void checkBlue();
    void publish();
    bool inspect(bool force);
    void refreshReadings();
    void refreshOption(size_t option);
    bool sleepingOrStopping();
    void blocked(size_t setting, uint64_t revision);
    void cancelPending();
    void invalidateRequests();
    void apply(size_t setting, const Request& request);

    HWND window_;
    Journal& journal_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_{};
    bool sleeping_{};
    uint64_t refresh_{1};
    uint64_t generation_{};
    std::array<uint64_t, optionCount> cancelled_{};
    std::array<std::optional<Request>, optionCount> pending_{};
    std::optional<ModeRequest> pendingMode_;
    Snapshot delivered_;

    // Owned by the worker thread.
    Snapshot state_;
    std::optional<Target> target_;
    Monitor monitor_;
    MonitorOptions options_;
    std::wstring lastPath_;
    Clock::time_point retryAt_{};
    size_t nextOption_{optionCount};
    std::thread thread_;
};

}
