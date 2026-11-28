#include "worker.hpp"

#include <algorithm>
#include <utility>

namespace aster {
using namespace std::chrono_literals;

namespace {
constexpr wchar_t muteVolumeKey[] = L"Software\\AsterEcran\\VolumeBeforeMute";

std::optional<DWORD> savedVolume(const Target& target) {
    DWORD value{}, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, muteVolumeKey, target.path.c_str(), RRF_RT_REG_DWORD,
                     nullptr, &value, &size) != ERROR_SUCCESS || !value || !validOption(volume, value))
        return {};
    return value;
}

void clearSavedVolume(const Target& target) {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, muteVolumeKey, target.path.c_str());
}
}

bool nativeGamut(const Snapshot& state) {
    const auto& current = state.settings[gamut];
    return !current.available || !current.last || current.last->value == 0;
}

bool optionAvailable(const Snapshot& state, size_t option) {
    const auto confirmed = [&](size_t index, DWORD value) {
        const auto& setting = state.settings[index];
        return setting.available && setting.last && setting.last->value == value;
    };
    if (state.screen != Screen::ready || !state.settings[option].available)
        return false;
    if (option == gamut)
        return state.blue.mode == Blue::off || !nativeGamut(state);
    if (option >= lightEffect && (!state.settings[lightLevel].available || confirmed(lightLevel, 0)))
        return false;
    return option < lightRed || (confirmed(lightEffect, 2) && confirmed(lightPattern, 4));
}

Worker::Worker(HWND window, Journal& journal)
    : window_(window), journal_(journal), thread_([this] { run(); }) {}

Worker::~Worker() {
    stop();
    thread_.join();
}

void Worker::stop() {
    std::lock_guard lock(mutex_);
    stopping_ = true;
    wake_.notify_one();
}

uint64_t Worker::refresh(bool topology) {
    std::lock_guard lock(mutex_);
    if (topology)
        invalidateRequests();
    wake_.notify_one();
    return ++refresh_;
}

uint64_t Worker::sleep(bool suspended) {
    std::lock_guard lock(mutex_);
    if (suspended && !sleeping_)
        invalidateRequests();
    sleeping_ = suspended;
    wake_.notify_one();
    return ++refresh_;
}

// Called under mutex_ even if the worker is currently inside a driver call.
void Worker::invalidateRequests() {
    ++generation_;
    for (size_t i = 0; i < pending_.size(); ++i) {
        if (pending_[i])
            cancelled_[i] = pending_[i]->revision;
        pending_[i].reset();
    }
}

void Worker::submit(size_t setting, DWORD value, uint64_t revision) {
    std::lock_guard lock(mutex_);
    pending_[setting] = Request{value, revision, generation_, Clock::now() + 85ms};
    wake_.notify_one();
}

void Worker::submitMode(Mode mode, bool enabled, uint64_t revision, uint64_t connection) {
    std::lock_guard lock(mutex_);
    pendingMode_ = ModeRequest{mode, enabled, revision, connection, generation_};
    wake_.notify_one();
}

Snapshot Worker::snapshot() {
    std::lock_guard lock(mutex_);
    return delivered_;
}

void Worker::publish() {
    std::lock_guard lock(mutex_);
    delivered_ = state_;
    if (!stopping_)
        PostMessageW(window_, workerUpdate, 0, 0);
}

bool Worker::sleepingOrStopping() {
    std::lock_guard lock(mutex_);
    return sleeping_ || stopping_;
}

void Worker::blocked(size_t setting, uint64_t revision) {
    auto& value = state_.settings[setting];
    if (revision < value.completed)
        return;
    value.completed = revision;
    value.result = Result::blocked;
    value.writeError = 0;
}

void Worker::cancelPending() {
    std::lock_guard lock(mutex_);
    for (size_t i = 0; i < pending_.size(); ++i) {
        if (pending_[i])
            blocked(i, pending_[i]->revision);
        pending_[i].reset();
    }
}

bool Worker::inspect(bool force) {
    const auto before = state_.screen;
    const auto previousError = state_.error;
    const auto previousHdr = state_.hdr;
    const auto start = Clock::now();
    auto discovered = detect();
    if (force || !discovered.target)
        journal_.event("detect", start, -1, 0, discovered.error);
    state_.error = discovered.error;

    const bool changed = discovered.target && (!target_ ||
        target_->path != discovered.target->path || target_->logical != discovered.target->logical ||
        target_->adapter.HighPart != discovered.target->adapter.HighPart ||
        target_->adapter.LowPart != discovered.target->adapter.LowPart || target_->id != discovered.target->id);
    if (changed || (target_ && !discovered.target)) {
        ++state_.connection;
        cancelPending();
    }
    const bool differentMonitor = discovered.target && lastPath_ != discovered.target->path;
    if (discovered.target)
        lastPath_ = discovered.target->path;
    if (changed || force || !discovered.target) {
        monitor_.close();
        options_.unbind();
    }
    target_ = std::move(discovered.target);

    if (!target_) {
        state_.hdr = {};
        state_.screen = state_.error == ERROR_NOT_FOUND ? Screen::unplugged :
            state_.error == ERROR_DUP_NAME ? Screen::ambiguous : Screen::unavailable;
    } else {
        state_.hdr = hdrSettings(*target_);
        const auto active = state_.hdr.active;
        const bool hdrEnabled = active == Hdr::on || state_.hdr.enabled.value_or(false);
        state_.screen = hdrEnabled ? Screen::hdr : active == Hdr::unknown ? Screen::hdrUnknown : Screen::ready;
        if (!monitor_.handle()) {
            const auto openStart = Clock::now();
            state_.error = monitor_.open(*target_);
            journal_.event("open", openStart, -1, 0, state_.error);
        }
        if (!monitor_.handle() && state_.screen == Screen::ready)
            state_.screen = state_.error == ERROR_DUP_NAME ? Screen::ambiguous : Screen::unavailable;
    }

    if (state_.screen != Screen::ready) {
        cancelPending();
        state_.blue = {};
    }
    if (before != state_.screen || changed || force || previousError != state_.error) {
        for (auto& setting : state_.settings) {
            setting.available = false;
            setting.readError = 0;
            if (differentMonitor)
                setting.last.reset();
        }
        state_.reading = monitor_.handle() != nullptr;
        nextOption_ = state_.reading ? profileOptionCount : optionCount;
        publish();
        return state_.reading;
    }
    if (state_.hdr != previousHdr)
        publish();
    return false;
}

void Worker::refreshReadings() {
    bool failed = false;
    for (size_t i = 0; i < profileOptionCount && !sleepingOrStopping(); ++i) {
        auto& value = state_.settings[i];
        const auto start = Clock::now();
        const auto reading = read(monitor_.handle(), i);
        journal_.event("read", start, static_cast<int>(i), reading.value, reading.error);
        value.available = reading.ok();
        value.readError = reading.error;
        if (reading.ok())
            value.last = reading;
        else
            failed = true;
    }
    checkBlue();
    const bool blueReadFailed = state_.blue.mode == Blue::restore && state_.blue.error;
    retryAt_ = failed || blueReadFailed ? Clock::now() + 6s : Clock::time_point::max();
    state_.reading = false;
    publish();
}

void Worker::refreshOption(size_t option) {
    auto& value = state_.settings[option];
    const auto start = Clock::now();
    const auto reading = options_.read(monitor_.handle(), option);
    value.available = reading.ok();
    value.readError = reading.error;
    if (reading.ok())
        value.last = reading;
    journal_.event("option-read", start, static_cast<int>(option), reading.value, reading.error);
    publish();
}

void Worker::apply(size_t i, const Request& request) {
    const auto originalTopology = state_.connection;
    if (inspect(false))
        refreshReadings();

    auto& value = state_.settings[i];
    bool interrupted;
    {
        std::lock_guard lock(mutex_);
        if (stopping_ || (pending_[i] && pending_[i]->revision > request.revision))
            return;

        interrupted = sleeping_ || request.generation != generation_ || originalTopology != state_.connection;
        if (!interrupted && refresh_ != state_.refreshed) {
            pending_[i] = request;
            return;
        }
    }
    if (interrupted || !optionAvailable(state_, i) || !value.last ||
        !validOption(i, request.value) || request.value > value.last->maximum ||
        (i == gamut && request.value != 0 && state_.blue.mode != Blue::off)) {
        blocked(i, request.revision);
        publish();
        return;
    }

    if (i == mute && request.value == 1) {
        const auto previous = options_.read(monitor_.handle(), volume);
        if (!previous.ok() || sleepingOrStopping() || (previous.value &&
            RegSetKeyValueW(HKEY_CURRENT_USER, muteVolumeKey, target_->path.c_str(),
                           REG_DWORD, &previous.value, sizeof(previous.value)) != ERROR_SUCCESS)) {
            blocked(i, request.revision);
            publish();
            return;
        }
        if (!previous.value)
            clearSavedVolume(*target_);
    }
    auto start = Clock::now();
    DWORD written = options_.write(monitor_.handle(), i, request.value);
    journal_.event("write", start, static_cast<int>(i), request.value, written);

    Reading actual{0, 0, ERROR_RETRY};
    if (!sleepingOrStopping()) {
        start = Clock::now();
        actual = options_.read(monitor_.handle(), i);
        journal_.event("confirm", start, static_cast<int>(i), actual.value, actual.error);
    }
    // This firmware reads zero volume while muted and can ignore VCP unmute.
    if (i == mute && request.value == 2 && actual.ok() && actual.value == 1 && !sleepingOrStopping()) {
        if (const auto previous = savedVolume(*target_)) {
            start = Clock::now();
            written = options_.write(monitor_.handle(), volume, *previous);
            journal_.event("unmute-volume", start, -1, *previous, written);
            if (!sleepingOrStopping()) {
                start = Clock::now();
                actual = options_.read(monitor_.handle(), mute);
                journal_.event("confirm", start, static_cast<int>(i), actual.value, actual.error);
            }
        }
    }
    value.available = actual.ok();
    value.readError = actual.error;
    if (actual.ok())
        value.last = actual;
    else
        retryAt_ = Clock::now() + 6s;

    value.completed = request.revision;
    value.writeError = written;
    value.result = written ? Result::refused : !actual.ok() ? Result::unverified :
        actual.value == request.value ? Result::confirmed : Result::different;
    publish();
    journal_.event("request-done", request.due - 85ms, static_cast<int>(i), request.value, written);
    if (i == gamut && !sleepingOrStopping())
        refreshReadings();
    if ((i == mute || i == volume) && !sleepingOrStopping()) {
        refreshOption(i == mute ? volume : mute);
        const auto& audio = state_.settings[mute];
        if (audio.available && audio.last && audio.last->value == 2)
            clearSavedVolume(*target_);
    }
    if (i == lightLevel || i == lightEffect || i == lightPattern) {
        nextOption_ = std::min(nextOption_, i + 1);
        for (size_t dependent = i + 1; dependent < optionCount; ++dependent)
            state_.settings[dependent].available = false;
        publish();
    }
}

void Worker::checkBlue() {
    state_.blue = state_.screen == Screen::ready && !sleepingOrStopping() ?
        blueStatus(*target_, monitor_.handle()) : BlueStatus{};
}

DWORD Worker::changeHdr(bool enabled) {
    if (!state_.hdr.supported || !state_.hdr.enabled)
        return ERROR_NOT_SUPPORTED;
    if (*state_.hdr.enabled == enabled)
        return ERROR_SUCCESS;

    const auto path = target_->path;
    monitor_.close();
    const DWORD requested = setWindowsHdr(*target_, enabled);
    if (requested)
        return requested;
    // Windows may briefly rebuild the display path while the signal changes.
    for (int attempt = 0; attempt < 20 && !sleepingOrStopping(); ++attempt) {
        const auto current = detect();
        if (current.target && current.target->path == path && hdrSettings(*current.target).enabled == enabled)
            return ERROR_SUCCESS;
        std::this_thread::sleep_for(100ms);
    }
    return ERROR_RETRY;
}

void Worker::applyMode(const ModeRequest& request) {
    const auto start = Clock::now();
    const bool readingNeeded = inspect(false);
    bool interrupted;
    {
        std::lock_guard lock(mutex_);
        interrupted = sleeping_ || stopping_ || request.generation != generation_ ||
            request.connection != state_.connection;
    }
    DWORD error = ERROR_OPERATION_ABORTED;
    if (!interrupted && target_) {
        if (request.mode == Mode::hdr) {
            const bool ambiguous = state_.screen == Screen::ambiguous;
            error = ambiguous ? ERROR_DUP_NAME : changeHdr(request.enabled);
            if (!sleepingOrStopping() && inspect(true))
                refreshReadings();
        } else if (state_.screen == Screen::ready) {
            error = !nativeGamut(state_) ? ERROR_NOT_SUPPORTED : setBlue(*target_, monitor_.handle(), request.enabled, [&] {
                if (sleepingOrStopping())
                    return false;
                const auto current = detect();
                if (!current.target || current.target->path != target_->path ||
                    current.target->logical != target_->logical || current.target->id != target_->id ||
                    current.target->adapter.HighPart != target_->adapter.HighPart ||
                    current.target->adapter.LowPart != target_->adapter.LowPart)
                    return false;
                const auto hdr = hdrSettings(*current.target);
                return hdr.active == Hdr::off && !hdr.enabled.value_or(false);
            });
            if (!sleepingOrStopping()) {
                const bool reread = inspect(false);
                if (reread || state_.screen == Screen::ready)
                    refreshReadings();
            }
        }
    }
    if (state_.reading && readingNeeded && !sleepingOrStopping())
        refreshReadings();
    state_.modeCompleted = request.revision;
    state_.modeError = error;
    journal_.event(request.mode == Mode::hdr ? "mode-hdr" : "mode-blue", start, -1, request.enabled, error);
    publish();
}

void Worker::run() {
    auto nextCheck = Clock::now();
    for (;;) {
        bool sleeping{}, check{}, hasCancelled{}, readExtra{};
        uint64_t refreshNumber{};
        std::optional<Request> request;
        std::optional<ModeRequest> mode;
        size_t index{};
        {
            std::unique_lock lock(mutex_);
            const auto now = Clock::now();
            if (stopping_)
                break;
            sleeping = sleeping_;
            if (!sleeping && refresh_ != state_.refreshed)
                refreshNumber = refresh_;
            for (size_t i = 0; i < cancelled_.size(); ++i) {
                if (const auto revision = std::exchange(cancelled_[i], 0)) {
                    blocked(i, revision);
                    hasCancelled = true;
                }
            }
            check = !sleeping && now >= nextCheck;
            auto deadline = sleeping ? Clock::time_point::max() : nextCheck;
            if (pendingMode_ && (sleeping || (!refreshNumber && !check))) {
                mode = std::exchange(pendingMode_, std::nullopt);
                if (sleeping) {
                    state_.modeCompleted = mode->revision;
                    state_.modeError = ERROR_OPERATION_ABORTED;
                    hasCancelled = true;
                }
            }
            if (!sleeping && !refreshNumber && !check && !mode) {
                for (size_t i = 0; i < pending_.size(); ++i) {
                    if (pending_[i] && pending_[i]->due <= deadline) {
                        deadline = pending_[i]->due;
                        index = i;
                    }
                }
                if (deadline <= now)
                    request = std::exchange(pending_[index], std::nullopt);
                readExtra = nextOption_ < optionCount && deadline > now + 120ms;
            }
            if (!hasCancelled && ((sleeping && state_.screen == Screen::asleep) ||
                (!sleeping && !refreshNumber && !check && !request && !mode && !readExtra))) {
                if (sleeping)
                    wake_.wait(lock);
                else
                    wake_.wait_until(lock, deadline);
                continue;
            }
        }

        if (sleeping) {
            monitor_.close();
            options_.unbind();
            nextOption_ = optionCount;
            cancelPending();
            state_.screen = Screen::asleep;
            state_.blue = {};
            state_.reading = false;
            for (auto& value : state_.settings)
                value.available = false;
            publish();
        } else if (refreshNumber || check) {
            const bool reopened = inspect(refreshNumber != 0);
            if (reopened || (monitor_.handle() && Clock::now() >= retryAt_)) {
                refreshReadings();
                nextOption_ = profileOptionCount;
            }
            if (refreshNumber) {
                state_.refreshed = refreshNumber;
                publish();
            }
            nextCheck = Clock::now() + 2s;
        } else if (mode) {
            applyMode(*mode);
        } else if (request) {
            apply(index, *request);
        } else if (hasCancelled) {
            publish();
        } else if (readExtra && !sleepingOrStopping()) {
            if (nextOption_ == gamut) {
                const auto bindStart = Clock::now();
                const auto error = options_.bind(*target_);
                journal_.event("option-driver", bindStart, -1, 0, error);
            }
            refreshOption(nextOption_++);
        }
    }
    monitor_.close();
    options_.close();
}

}
