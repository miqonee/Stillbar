#pragma once
#include <windows.h>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace islands::updates {
using Version = std::array<unsigned, 3>;
using Bytes = std::vector<unsigned char>;
inline constexpr wchar_t installer_name[] = L"Stillbar-Setup.exe";
inline constexpr size_t max_asset = 32 * 1024 * 1024;

struct Release {
    std::wstring tag;
    std::wstring digest;
    size_t size{};
};
struct Result {
    std::optional<Release> available;
    Bytes installer;
    std::wstring message;
};
std::optional<Version> parse_tag(std::wstring_view tag);
Result read_release(std::wstring_view json, const Version& current);
bool verified(const Release& release, const Bytes& bytes);
Result check();
Result download(const Release& release);
bool launch(const Release& release, const Bytes& bytes, const std::filesystem::path& directory, bool resume);
void cleanup();

class Job {
    struct State;
    std::shared_ptr<State> state;
public:
    bool busy() const { return state != nullptr; }
    bool start(std::optional<Release> release);
    std::optional<Result> take();
};
}
