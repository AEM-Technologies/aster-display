#pragma once

#include "monitor.hpp"
#include <functional>

namespace aster {

enum class Blue { unavailable, off, on, restore };

struct BlueStatus {
    Blue mode{Blue::unavailable};
    DWORD error{};
};

BlueStatus blueStatus(const Target& target, HANDLE monitor);
DWORD setBlue(const Target& target, HANDLE monitor, bool enable,
              const std::function<bool()>& stillWritable);

}
