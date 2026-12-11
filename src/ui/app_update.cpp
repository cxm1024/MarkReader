#include "ui/app_update.h"

#include <shellapi.h>
#include <shobjidl.h>
#include <winhttp.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <optional>
#include <thread>
#include <vector>

namespace mr {
namespace {

constexpr std::wstring_view kCurrentVersion = L"v1.2.4";
constexpr wchar_t kGitHub[] = L"github.com";
constexpr wchar_t kAssetHost[] = L"release-assets.githubusercontent.com";
constexpr wchar_t kLatest[] = L"/cxm1024/MarkReader/releases/latest";
constexpr std::wstring_view kTagUrl = L"https://github.com/cxm1024/MarkReader/releases/tag/";
constexpr std::wstring_view kAssetUrl = L"https://release-assets.githubusercontent.com";

std::optional<std::array<unsigned, 3>> ParseVersion(std::wstring_view tag) {
    if (!tag.starts_with(L'v')) return {};
    tag.remove_prefix(1);
    std::array<unsigned, 3> version{};
    for (size_t i = 0; i < version.size(); ++i) {
        const auto dot = tag.find(L'.');
        if ((dot == tag.npos) != (i == version.size() - 1)) return {};
        const auto part = tag.substr(0, dot);
        if (part.empty() || part.size() > 9 || (part.size() > 1 && part.front() == L'0')) return {};
        for (const wchar_t ch : part) {
            if (ch < L'0' || ch > L'9') return {};
            version[i] = version[i] * 10 + (ch - L'0');
        }
        if (dot != tag.npos) tag.remove_prefix(dot + 1);
    }
    return version;
}

using HttpHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
using FileHandle = std::unique_ptr<void, decltype(&CloseHandle)>;

struct Request {
    HttpHandle session{nullptr, WinHttpCloseHandle};
    HttpHandle connection{nullptr, WinHttpCloseHandle};
    HttpHandle handle{nullptr, WinHttpCloseHandle};

    bool Send(const wchar_t* host, const wchar_t* path, const wchar_t* method, DWORD status) {
        session.reset(WinHttpOpen(L"MarkReader", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        DWORD attempts = 1;
        if (!session || !WinHttpSetTimeouts(session.get(), 4000, 4000, 4000, 6000) ||
            !WinHttpSetOption(session.get(), WINHTTP_OPTION_CONNECT_RETRIES, &attempts, sizeof(attempts))) return false;
        connection.reset(WinHttpConnect(session.get(), host, INTERNET_DEFAULT_HTTPS_PORT, 0));
        if (!connection) return false;
        handle.reset(WinHttpOpenRequest(connection.get(), method, path, nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
        return handle && WinHttpSetOption(handle.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) &&
               WinHttpSendRequest(handle.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
               WinHttpReceiveResponse(handle.get(), nullptr) && NumberHeader(WINHTTP_QUERY_STATUS_CODE) == status;
    }

    DWORD NumberHeader(DWORD query) const {
        DWORD value = 0, size = sizeof(value);
        return WinHttpQueryHeaders(handle.get(), query | WINHTTP_QUERY_FLAG_NUMBER,
                                   WINHTTP_HEADER_NAME_BY_INDEX, &value, &size, WINHTTP_NO_HEADER_INDEX) ? value : 0;
    }

    std::wstring Location() const {
        wchar_t value[4096];
        DWORD size = sizeof(value);
        if (!WinHttpQueryHeaders(handle.get(), WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                 value, &size, WINHTTP_NO_HEADER_INDEX)) return {};
        return std::wstring(value, size / sizeof(wchar_t));
    }
};

template <class F>
auto InBackground(F work) -> std::future<decltype(work())> {
    try {
        // Unlike std::async, destroying this future never waits for the network.
        std::packaged_task<decltype(work())()> task([work = std::move(work)] {
            try { return work(); } catch (...) { return decltype(work()){}; }
        });
        auto result = task.get_future();
        std::thread(std::move(task)).detach();
        return result;
    } catch (const std::system_error&) {
        return {};
    }
}

bool SaveWithWindowsPolicy(const std::wstring& path, const std::wstring& source) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return false;
    Microsoft::WRL::ComPtr<IAttachmentExecute> attachment;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_AttachmentServices, nullptr, CLSCTX_INPROC_SERVER,
                                         IID_PPV_ARGS(attachment.GetAddressOf()))) &&
              SUCCEEDED(attachment->SetLocalPath(path.c_str())) && SUCCEEDED(attachment->SetSource(source.c_str())) &&
              SUCCEEDED(attachment->Save());
    attachment.Reset();
    CoUninitialize();
    return ok;
}

std::unique_ptr<UpdateInstaller> FetchInstaller(const std::wstring& tag) {
    if (!ParseVersion(tag)) return {};
    const auto path = L"/cxm1024/MarkReader/releases/download/" + tag + L"/MarkReaderSetup.exe";
    Request github;
    if (!github.Send(kGitHub, path.c_str(), L"GET", 302)) return {};
    const auto location = github.Location();
    if (!location.starts_with(kAssetUrl) || location.size() <= kAssetUrl.size() ||
        location[kAssetUrl.size()] != L'/') return {};

    Request asset;
    if (!asset.Send(kAssetHost, location.c_str() + kAssetUrl.size(), L"GET", 200)) return {};
    const DWORD length = asset.NumberHeader(WINHTTP_QUERY_CONTENT_LENGTH);
    if (length < 2 || length > 32 * 1024 * 1024) return {};

    // Keep partial downloads off disk and never hand a truncated installer to the shell.
    std::vector<char> bytes(length);
    const auto deadline = GetTickCount64() + 120000;
    for (DWORD total = 0; total < length;) {
        DWORD read = 0;
        if (GetTickCount64() >= deadline ||
            !WinHttpReadData(asset.handle.get(), bytes.data() + total, std::min<DWORD>(65536, length - total), &read) ||
            !read) return {};
        total += read;
    }
    if (bytes[0] != 'M' || bytes[1] != 'Z') return {};

    wchar_t temp[MAX_PATH], id[39];
    GUID guid{};
    const DWORD temp_len = GetTempPathW(MAX_PATH, temp);
    if (!temp_len || temp_len >= MAX_PATH || FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, id, 39)) return {};
    auto installer = std::make_unique<UpdateInstaller>();
    auto file_path = std::wstring(temp) + L"MarkReaderSetup-" + id + L".exe";
    HANDLE raw = CreateFileW(file_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (raw == INVALID_HANDLE_VALUE) return {};
    FileHandle file(raw, CloseHandle);
    installer->path = std::move(file_path);
    DWORD written = 0;
    if (!WriteFile(file.get(), bytes.data(), length, &written, nullptr) || written != length) return {};
    file.reset();
    if (!SaveWithWindowsPolicy(installer->path, L"https://github.com" + path)) return {};
    return installer;
}

}  // namespace

std::wstring NewerReleaseTag(std::wstring_view location, std::wstring_view current) {
    if (!location.starts_with(kTagUrl)) return {};
    auto tag = location.substr(kTagUrl.size());
    while (!tag.empty() && (tag.back() == L'\0' || tag.back() == L'\r' || tag.back() == L'\n')) {
        tag.remove_suffix(1);
    }
    const auto available = ParseVersion(tag), installed = ParseVersion(current);
    return available && installed && *available > *installed ? std::wstring(tag) : std::wstring{};
}

std::future<std::wstring> CheckForUpdate() {
    return InBackground([] {
        Request latest;
        return latest.Send(kGitHub, kLatest, L"HEAD", 302)
            ? NewerReleaseTag(latest.Location(), kCurrentVersion) : std::wstring{};
    });
}

std::future<std::unique_ptr<UpdateInstaller>> DownloadUpdate(std::wstring tag) {
    return InBackground([tag = std::move(tag)] { return FetchInstaller(tag); });
}

UpdateInstaller::~UpdateInstaller() {
    if (!path.empty()) DeleteFileW(path.c_str());
}

bool UpdateInstaller::Open(HWND owner) {
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
        return false;
    }
    path.clear();  // Windows may still need the file to start the installer.
    return true;
}

}  // namespace mr
