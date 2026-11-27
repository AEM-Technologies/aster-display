#pragma once

#include <windows.h>
#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace aster {

using Values = std::array<std::optional<DWORD>, 2>;
using Profiles = std::map<std::wstring, Values>;

class ProfileStore {
public:
    bool load();
    bool save(const std::wstring& name, const Values& values);
    const Profiles& entries() const { return profiles_; }
    bool usable() const { return usable_; }
    static bool validName(const std::wstring& name);

private:
    std::filesystem::path file_;
    Profiles profiles_;
    bool usable_{false};
};

}
