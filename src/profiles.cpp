#include "profiles.hpp"

#include <shlobj.h>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <string_view>
#include <system_error>

namespace aster {
namespace {
constexpr std::string_view header{"AsterEcran-v1\n"};

std::wstring decode(std::string_view value) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), nullptr, 0);
    std::wstring result(size, L'\0');
    if (size)
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                            static_cast<int>(value.size()), result.data(), size);
    return result;
}

std::string encode(const std::wstring& value) {
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size)
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                            static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

bool parseValue(std::string_view value, std::optional<DWORD>& setting) {
    if (value == "-")
        return true;
    DWORD parsed{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (error != std::errc{} || end != value.data() + value.size() || parsed > 0xffff)
        return false;
    setting = parsed;
    return true;
}

}

bool ProfileStore::validName(const std::wstring& name) {
    if (name.empty() || name.size() > 40 || name.front() == L' ' || name.back() == L' ')
        return false;
    return std::none_of(name.begin(), name.end(), [](wchar_t c) { return c < 32 || c == 127; })
        && !encode(name).empty();
}

bool ProfileStore::load() {
    PWSTR folder{};
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &folder)))
        return false;
    file_ = std::filesystem::path(folder) / L"AsterEcran" / L"profils.tsv";
    CoTaskMemFree(folder);

    std::error_code error;
    if (!std::filesystem::exists(file_, error))
        return usable_ = !error;
    const auto size = std::filesystem::file_size(file_, error);
    if (error || size > 131072)
        return false;
    std::ifstream input(file_, std::ios::binary);
    std::string content(static_cast<size_t>(size), '\0');
    if (!input.read(content.data(), static_cast<std::streamsize>(content.size())) || !content.starts_with(header))
        return false;

    Profiles loaded;
    std::string_view lines(content);
    lines.remove_prefix(header.size());
    while (!lines.empty()) {
        const auto eol = lines.find('\n');
        if (eol == lines.npos)
            return false;
        const auto line = lines.substr(0, eol);
        lines.remove_prefix(eol + 1);
        const auto first = line.find('\t');
        if (first == line.npos)
            return false;
        const auto second = line.find('\t', first + 1);
        if (second == line.npos)
            return false;
        auto name = decode(line.substr(0, first));
        Values values{};
        if (!validName(name) || !parseValue(line.substr(first + 1, second - first - 1), values[0]) ||
            !parseValue(line.substr(second + 1), values[1]) || (!values[0] && !values[1]) ||
            !loaded.emplace(std::move(name), values).second)
            return false;
    }
    profiles_ = std::move(loaded);
    return usable_ = true;
}

bool ProfileStore::save(const std::wstring& name, const Values& values) {
    if (!usable_ || !validName(name) || (!values[0] && !values[1]))
        return false;
    auto updated = profiles_;
    updated.insert_or_assign(name, values);
    std::string content(header);
    for (const auto& [profile, settings] : updated) {
        content += encode(profile);
        for (auto value : settings) {
            content += '\t';
            content += value ? std::to_string(*value) : "-";
        }
        content += '\n';
    }
    if (content.size() > 131072)
        return false;

    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    if (error)
        return false;
    // The application is single-instance. Keep the temporary file on the same volume.
    auto temporary = file_;
    temporary += L".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        output.close();
        if (!output) {
            DeleteFileW(temporary.c_str());
            return false;
        }
    }
    if (!MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    profiles_ = std::move(updated);
    return true;
}

}
