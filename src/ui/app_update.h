#pragma once

#include <windows.h>

#include <future>
#include <memory>
#include <string>
#include <string_view>

namespace mr {

struct UpdateInstaller {
    std::wstring path;
    ~UpdateInstaller();
    bool Open(HWND owner);
};

std::wstring NewerReleaseTag(std::wstring_view location, std::wstring_view current);
std::future<std::wstring> CheckForUpdate();
std::future<std::unique_ptr<UpdateInstaller>> DownloadUpdate(std::wstring tag);

}  // namespace mr
