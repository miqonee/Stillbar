#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "updates.hpp"
#include <winrt/base.h>
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using namespace islands::updates;
std::wstring replace(std::wstring input, std::wstring_view from, std::wstring_view to) {
    const auto at=input.find(from);
    assert(at!=std::wstring::npos);
    return input.replace(at,from.size(),to);
}

int wmain(int count, wchar_t** args) {
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    winrt::init_apartment();
    const Version current{0,7,1};
    assert(parse_tag(L"v0.7.1")==current);
    assert(parse_tag(L"v0.10.0")>current);
    assert(parse_tag(L"v0.7.0")<current);
    for (auto v:{L"1.2.3",L"v1.2.3-rc.1",L"v1..2",L"v01.2.3",L"v0.7.",L"v1.0.1.0",L"v65536.2.3",L"v+1.2.3",L"v1.2.3/.."})
        assert(!parse_tag(v));
    const std::wstring sample=LR"({"tag_name":"v0.7.2","draft":false,"prerelease":false,"assets":[
      {"name":"Stillbar-win-x64.zip"},
      {"name":"Stillbar-Setup.exe","size":3,"state":"uploaded",
       "digest":"sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
       "browser_download_url":"https://github.com/miqonee/Stillbar/releases/download/v0.7.2/Stillbar-Setup.exe"}
    ]})";
    auto parsed=read_release(sample,current);
    assert(parsed.available && parsed.available->tag==L"v0.7.2");
    assert(verified(*parsed.available,{'a','b','c'}));
    assert(!verified(*parsed.available,{'a','b','d'}));
    assert(!verified(*parsed.available,{'a','b'}));
    assert(!read_release(sample,{0,7,2}).available);
    assert(!read_release(sample,{0,8,0}).available);
    for (auto json:{std::wstring(L"not JSON"),std::wstring(L"{}"),
        replace(sample,L"\"draft\":false",L"\"draft\":true"),
        replace(sample,L"\"prerelease\":false",L"\"prerelease\":true"),
        replace(sample,L"sha256:",L"sha512:"),
        replace(sample,L"\"size\":3",L"\"size\":0"),
        replace(sample,L"\"size\":3",L"\"size\":33554433"),
        replace(sample,L"\"digest\"",L"\"missing\""),
        replace(sample,L"Stillbar-Setup.exe",L"Wrong.exe"),
        replace(sample,L"uploaded",L"starter"),
        replace(sample,L"https://github.com",L"https://github.com.example.com"),
        replace(sample,L"/download/v0.7.2/",L"/download/v0.7.1/"),
        replace(sample,L"https://",L"http://")})
        assert(!read_release(json,current).available);
    if(count==4){
        std::ifstream file(args[1],std::ios::binary);
        Bytes actual{std::istreambuf_iterator<char>(file),{}};
        assert(!actual.empty());
        Release real{args[2],std::wstring(L"sha256:")+args[3],actual.size()};
        assert(verified(real,actual));
        actual[actual.size()/2]^=1;
        assert(!verified(real,actual));
    }
    if(count==2 && std::wstring_view(args[1])==L"--live"){
        const auto result=check();
        std::puts(winrt::to_string(result.message).c_str());
        if(!result.available && result.message!=L"На GitHub пока нет стабильных релизов." &&
           result.message!=L"Установлена актуальная версия.")return 2;
        if(result.available)assert(!download(*result.available).installer.empty());
    }
    std::puts("PASS: semantic versions, stable releases, asset origin, length and SHA-256");
}
