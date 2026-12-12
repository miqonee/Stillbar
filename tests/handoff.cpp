#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "updates.hpp"
#include <fstream>
#include <iterator>

using namespace islands::updates;
namespace fs = std::filesystem;

// Stand in for both ends of a portable update without opening the user's
// settings window, registering a host or attaching a player to the taskbar.
int wmain(int count, wchar_t** args) {
    if (count == 2) {
        if (std::wstring_view(args[1]) == L"--refresh-browser") return 0;
        if (std::wstring_view(args[1]) != L"--updated-active") return 2;
        std::ofstream proof(fs::path(args[0]).parent_path() / "restarted.txt");
        proof << "active";
        return proof.good() ? 0 : 3;
    }
    if (count != 5) return 4;
    const fs::path target{args[4]};
    if (!fs::exists(target / "portable-test.ini") || !SetEnvironmentVariableW(L"LOCALAPPDATA",args[4])) return 5;
    std::ifstream file(args[1],std::ios::binary);
    const Bytes content{std::istreambuf_iterator<char>(file),{}};
    Release release{args[2],std::wstring(L"sha256:")+args[3],content.size()};
    if (!verified(release,content)) return 6;
    auto wrong=release;
    wrong.tag=release.tag==L"v1.0.0" ? L"v2.0.0" : L"v1.0.0";
    if (launch(wrong,content,target,true)) return 7;
    return launch(release,content,target,true) ? 0 : 8;
}
