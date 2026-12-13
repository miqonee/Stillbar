#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "autostart.hpp"
#include "taskbar_startup.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>

using namespace islands;
namespace {
const std::wstring app=LR"(C:\Тест с пробелом\Stillbar.exe)";
const std::wstring other=LR"(D:\Portable\Stillbar.exe)";
const std::wstring exact=LR"("C:\Тест с пробелом\Stillbar.exe" --background)";

void commands(){
    using namespace autostart;
    assert(command(app)==exact);
    assert(matches(exact,app));
    const auto alternate=LR"(c:\тест с пробелом\STILLBAR.EXE)";
    assert(matches(exact,alternate));
    assert(!matches(exact,other));
    assert(!matches(command(other),app));
    assert(!matches(app+L" --background",app));
    assert(!matches(L"\""+app+L"\"",app));
    assert(!matches(L"\""+app+L"\" --BACKGROUND",app));
    assert(!matches(exact+L" --other",app));
    assert(!matches(exact+L'\0'+L"hidden",app));
    const std::wstring limit(max_command-1-suffix.size(),L'a');
    assert(matches(command(limit),limit));
    assert(!matches(command(limit+L"a"),limit+L"a"));
    std::puts("PASS: autostart command, Unicode path, quoting, length and exact switches");
}

void registration(){
    using namespace autostart;
    // Use a private subtree. No writes to the user's real startup entries.
    const auto name=L"Software\\Stillbar.AutostartTest."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());
    HKEY root=nullptr;
    DWORD created=0;
    assert(RegCreateKeyExW(HKEY_CURRENT_USER,name.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&root,&created)==ERROR_SUCCESS);
    assert(created==REG_CREATED_NEW_KEY);
    assert(!enabled(app,root));
    assert(set(false,app,root)==ERROR_SUCCESS);
    for(int i=0;i<2;++i)assert(set(true,app,root)==ERROR_SUCCESS && enabled(app,root));
    assert(set(false,other,root)==ERROR_SUCCESS && enabled(app,root));
    assert(set(true,other,root)==ERROR_SUCCESS && !enabled(app,root) && enabled(other,root));
    assert(set(false,app,root)==ERROR_SUCCESS && enabled(other,root));
    assert(set(true,std::wstring(max_command,L'a'),root)==ERROR_FILENAME_EXCED_RANGE && enabled(other,root));
    const auto replace=[&](const std::wstring& value,DWORD type){
        assert(RegSetKeyValueW(root,run_key,value_name,type,value.c_str(),
            static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS);
        assert(!enabled(app,root));
    };
    replace(exact,REG_EXPAND_SZ);
    replace(exact,REG_BINARY);
    replace(exact+L'\0'+L"trailing",REG_SZ);
    replace(std::wstring(300,L'x'),REG_SZ);
    replace(L"\""+app+L"\" --exit",REG_SZ);
    assert(set(true,app,root)==ERROR_SUCCESS && enabled(app,root));
    for(int i=0;i<2;++i)assert(set(false,app,root)==ERROR_SUCCESS && !enabled(app,root));
    RegCloseKey(root);
    assert(RegDeleteTreeW(HKEY_CURRENT_USER,name.c_str())==ERROR_SUCCESS);
    std::puts("PASS: private registry, stale path repair, other copy preserved and idempotent removal");
}

void shell_start(){
    using Action=TaskbarStartup::Action;
    TaskbarStartup state;
    const HRESULT missing=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    assert(state.observe(1,12,0)==Action::none);
    state.started(missing,100);
    assert(state.wanted() && state.waiting() && !state.due(599) && state.due(600));
    assert(state.observe(600,0,0)==Action::none && !state.due(601));
    assert(state.observe(700,12,0)==Action::connect && !state.waiting()); // early broadcast
    state.started(S_OK,701);
    assert(state.observe(800,12,12)==Action::none); // duplicate / DPI change
    assert(state.observe(900,13,12)==Action::connect); // new Explorer
    state.wait(1000);
    assert(state.due(1500) && state.observe(1500,14,0)==Action::connect); // missed broadcast
    state.started(missing,2000);
    assert(state.observe(62000,0,0)==Action::timeout && !state.due(90000));
    assert(state.observe(91000,15,0)==Action::connect); // late broadcast
    state.started(missing,92000);
    state.cancel();
    assert(!state.wanted() && !state.due(93000) && state.observe(93000,16,0)==Action::none);
    state.started(E_ACCESSDENIED,94000);
    assert(!state.wanted() && !state.waiting());
    unsigned calls=0,elapsed=0;
    auto wait=[&](DWORD delay){elapsed+=delay;return true;};
    assert(attach_when_ready([&]{return ++calls==3?S_OK:missing;},wait)==S_OK && calls==3 && elapsed==750);
    calls=elapsed=0;
    assert(attach_when_ready([&]{++calls;return E_ACCESSDENIED;},wait)==E_ACCESSDENIED && calls==1 && !elapsed);
    calls=0;
    assert(attach_when_ready([&]{++calls;return missing;},[](DWORD){return false;})==missing && calls==1);
    calls=0;
    assert(attach_when_ready([&]{++calls;return missing;},wait)==missing && calls==6 && elapsed==6750);
    std::puts("PASS: early logon, late and repeated shell events, restart, cancel and bounded XAML retries");
}
}

int wmain(int argc,wchar_t** argv){
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
    commands();
    shell_start();
    if(argc==2 && !wcscmp(argv[1],L"--registry"))registration();
    return 0;
}
