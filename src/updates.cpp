#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "updates.hpp"
#include "version.hpp"
#include <bcrypt.h>
#include <winhttp.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <thread>

namespace islands::updates {
namespace fs = std::filesystem;
namespace json = winrt::Windows::Data::Json;
namespace {
constexpr wchar_t api[] = L"https://api.github.com/repos/miqonee/Stillbar/releases/latest";
constexpr wchar_t base[] = L"https://github.com/miqonee/Stillbar/releases/download/";
constexpr wchar_t no_release[] = L"На GitHub пока нет стабильных релизов.";
constexpr wchar_t invalid[] = L"В релизе нет проверенного установщика для Windows x64.";
Result status(std::wstring message) { return {{}, {}, std::move(message)}; }

std::wstring installer_url(const std::wstring& tag) {
    return base + tag + L"/" + installer_name;
}
bool valid_digest(std::wstring_view digest) {
    return digest.size() == 71 && digest.starts_with(L"sha256:") &&
        digest.find_first_not_of(L"0123456789abcdef", 7) == std::wstring_view::npos;
}

using Http = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
struct Response {
    DWORD status{};
    Bytes data;
};

// Only the release asset may redirect, to GitHub's HTTPS asset storage.
Response get(std::wstring url, size_t limit, bool asset) {
    Http session{WinHttpOpen(L"Stillbar/" TEXT(STILLBAR_VERSION_STRING), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle};
    if (!session || !WinHttpSetTimeouts(session.get(), 6000, 8000, 10000, 15000)) return {};
    const auto deadline = GetTickCount64() + 120000;
    for (int hop = 0; hop < 4; ++hop) {
        if (!url.starts_with(L"https://") || url.find_first_of(L"\\\r\n") != std::wstring::npos) return {};
        const auto slash = url.find(L'/', 8);
        if (slash == std::wstring::npos) return {};
        const auto host = url.substr(8, slash - 8);
        if (hop == 0) {
            if (host != (asset ? L"github.com" : L"api.github.com")) return {};
        } else if (!asset || (host != L"release-assets.githubusercontent.com" &&
                              host != L"objects.githubusercontent.com")) return {};
        Http connection{WinHttpConnect(session.get(), host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle};
        if (!connection) return {};
        Http request{WinHttpOpenRequest(connection.get(), L"GET", url.c_str() + slash, nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE), WinHttpCloseHandle};
        DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
        const wchar_t* headers = asset ? L"Accept: application/octet-stream\r\n" :
            L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
            !WinHttpSendRequest(request.get(), headers, static_cast<DWORD>(-1), nullptr, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr)) return {};
        DWORD code = 0, length = sizeof(code);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &code, &length, nullptr)) return {};
        if (asset && (code == 301 || code == 302 || code == 303 || code == 307 || code == 308)) {
            wchar_t location[8192]{};
            length = sizeof(location);
            if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, nullptr, location, &length, nullptr)) return {};
            url = location;
            continue;
        }
        if (code != 200) return {code, {}};
        Bytes bytes;
        std::array<unsigned char, 32768> block{};
        DWORD count = 0;
        for (;;) {
            if (GetTickCount64() >= deadline ||
                !WinHttpReadData(request.get(), block.data(), static_cast<DWORD>(block.size()), &count)) return {};
            if (!count) return {code, std::move(bytes)};
            if (bytes.size() + count > limit) return {};
            bytes.insert(bytes.end(), block.begin(), block.begin() + count);
        }
    }
    return {};
}

fs::path cache() {
    wchar_t local[32768]{};
    const auto count = GetEnvironmentVariableW(L"LOCALAPPDATA", local, ARRAYSIZE(local));
    return count && count < ARRAYSIZE(local) ? fs::path(local) / L"Stillbar" / L"Updates" : fs::path{};
}
bool version_matches(const fs::path& path, const Version& expected) {
    DWORD unused{};
    const auto size = GetFileVersionInfoSizeW(path.c_str(), &unused);
    if (!size) return false;
    Bytes data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return false;
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    return VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) &&
        length >= sizeof(*info) && info->dwSignature == 0xfeef04bd &&
        info->dwFileVersionMS == static_cast<DWORD>(MAKELONG(expected[1], expected[0])) &&
        info->dwFileVersionLS == static_cast<DWORD>(MAKELONG(0, expected[2]));
}
struct FileCloser { void operator()(void* h) const { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); } };
using File = std::unique_ptr<void, FileCloser>;
}

std::optional<Version> parse_tag(std::wstring_view tag) {
    if (!tag.starts_with(L"v")) return {};
    tag.remove_prefix(1);
    Version value{};
    for (size_t i = 0; i < value.size(); ++i) {
        const auto dot = tag.find(L'.');
        if ((dot == tag.npos) != (i == 2)) return {};
        const auto part = tag.substr(0, dot);
        if (part.empty() || part.size() > 5 || (part.size() > 1 && part.front() == L'0')) return {};
        for (const auto digit : part) {
            if (digit < L'0' || digit > L'9') return {};
            value[i] = value[i] * 10 + (digit - L'0');
        }
        if (value[i] > 65535) return {};
        if (dot != tag.npos) tag.remove_prefix(dot + 1);
    }
    return value;
}

Result read_release(std::wstring_view text, const Version& current) {
    try {
        const auto root = json::JsonObject::Parse(text);
        if (root.GetNamedBoolean(L"draft") || root.GetNamedBoolean(L"prerelease")) return status(no_release);
        const std::wstring tag{root.GetNamedString(L"tag_name")};
        const auto version = parse_tag(tag);
        if (!version) return status(L"Не удалось определить версию релиза на GitHub.");
        if (*version <= current) return status(L"Установлена актуальная версия.");
        Result result;
        for (const auto& item : root.GetNamedArray(L"assets")) {
            const auto asset = item.GetObject();
            if (asset.GetNamedString(L"name") != installer_name) continue;
            const double size = asset.GetNamedNumber(L"size");
            const std::wstring digest{asset.GetNamedString(L"digest")};
            if (result.available || asset.GetNamedString(L"state") != L"uploaded" ||
                asset.GetNamedString(L"browser_download_url") != installer_url(tag) ||
                !valid_digest(digest) || !(size > 0 && size <= max_asset) || size != std::floor(size)) return status(invalid);
            result.available = Release{tag, digest, static_cast<size_t>(size)};
        }
        if (!result.available) return status(invalid);
        result.message = L"Доступна версия " + tag.substr(1) + L". Stillbar перезапустится с вашими настройками.";
        return result;
    } catch (const winrt::hresult_error&) {
        return status(L"Не удалось проверить данные релиза на GitHub.");
    }
}

bool verified(const Release& release, const Bytes& bytes) {
    if (!parse_tag(release.tag) || !valid_digest(release.digest) || bytes.empty() ||
        bytes.size() > max_asset || bytes.size() != release.size) return false;
    unsigned char digest[32]{};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
            static_cast<ULONG>(bytes.size()), digest, sizeof(digest)) < 0) return false;
    constexpr wchar_t hex[] = L"0123456789abcdef";
    size_t i = 7;
    for (const auto byte : digest) {
        if (release.digest[i++] != hex[byte >> 4] || release.digest[i++] != hex[byte & 15]) return false;
    }
    return true;
}

Result check() {
    const auto response = get(api, 1024 * 1024, false);
    if (response.status == 404) return status(no_release);
    if (response.status == 403 || response.status == 429) return status(L"GitHub ограничил запросы. Повторите проверку позже.");
    if (response.status != 200 || response.data.empty()) return status(L"Нет ответа от GitHub. Проверьте подключение к интернету.");
    constexpr unsigned numbers[]{STILLBAR_VERSION_NUMBERS};
    const std::string_view body(reinterpret_cast<const char*>(response.data.data()), response.data.size());
    return read_release(winrt::to_hstring(body), {numbers[0], numbers[1], numbers[2]});
}

Result download(const Release& release) {
    if (!parse_tag(release.tag) || release.size == 0 || release.size > max_asset) return status(invalid);
    auto response = get(installer_url(release.tag), release.size, true);
    if (response.status != 200) return status(L"Не удалось скачать обновление с GitHub. Попробуйте ещё раз.");
    if (!verified(release, response.data)) return status(L"Проверка SHA-256 не пройдена. Обновление отменено.");
    return {release, std::move(response.data), {}};
}

void cleanup() {
    const auto dir = cache();
    if (!dir.empty()) DeleteFileW((dir / installer_name).c_str());
}

bool launch(const Release& release, const Bytes& bytes, const fs::path& directory, bool resume) {
    try {
        const auto dir = cache();
        const auto version = parse_tag(release.tag);
        constexpr unsigned current[]{STILLBAR_VERSION_NUMBERS};
        if (dir.empty() || !version || *version <= Version{current[0],current[1],current[2]} ||
            !verified(release, bytes) || !directory.is_absolute() || directory == directory.root_path()) return false;
        fs::create_directories(dir);
        const auto path = dir / installer_name;
        cleanup();
        // Re-read and verify under a lock, held through process creation.
        File file{CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                             CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
        DWORD written = 0;
        if (file.get() == INVALID_HANDLE_VALUE ||
            !WriteFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) ||
            written != bytes.size() || !FlushFileBuffers(file.get())) return false;
        file.reset();
        File locked{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr)};
        LARGE_INTEGER size{};
        Bytes saved(bytes.size());
        if (locked.get() == INVALID_HANDLE_VALUE || !GetFileSizeEx(locked.get(), &size) ||
            size.QuadPart != static_cast<LONGLONG>(bytes.size()) ||
            !ReadFile(locked.get(), saved.data(), written, &written, nullptr) || written != bytes.size() ||
            !verified(release, saved) || !version_matches(path, *version)) return false;
        std::wstring args = L"\"" + path.wstring() + L"\" /S /UPDATE=" + (resume ? L"active" : L"inactive") +
            L" /WAITPID=" + std::to_wstring(GetCurrentProcessId()) + L" /D=" + directory.wstring();
        if (args.size() >= 1024) return false;
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(path.c_str(), args.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &startup, &process)) return false;
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
    } catch (...) { return false; }
}

// Workers never touch the window. Closing Stillbar discards any pending result.
struct Job::State {
    std::mutex mutex;
    std::optional<Result> value;
};
bool Job::start(std::optional<Release> release) {
    if (busy()) return false;
    try {
        state = std::make_shared<State>();
        std::thread([target = state, release = std::move(release)] {
            Result result;
            try {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                try { result = release ? download(*release) : check(); }
                catch (...) { result = status(L"Ошибка при проверке обновления. Повторите попытку."); }
                winrt::uninit_apartment();
            } catch (...) { result = status(L"Не удалось запустить проверку обновлений."); }
            std::lock_guard lock(target->mutex);
            target->value = std::move(result);
        }).detach();
        return true;
    } catch (...) { state.reset(); return false; }
}
std::optional<Result> Job::take() {
    auto current = state;
    if (!current) return {};
    std::lock_guard lock(current->mutex);
    if (!current->value) return {};
    state.reset();
    return std::move(current->value);
}
}
