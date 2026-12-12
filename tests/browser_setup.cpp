#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "browser_integration.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <iterator>

int wmain(int argc,wchar_t** argv){
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    using namespace islands::browser;
    namespace fs=std::filesystem;
    if(argc!=3)return 2;
    const auto key_name=L"Software\\Stillbar.SetupTest."+std::to_wstring(GetCurrentProcessId());
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,key_name.c_str(),0,nullptr,0,KEY_ALL_ACCESS,nullptr,&key,nullptr)!=ERROR_SUCCESS)return 3;
    if(RegOverridePredefKey(HKEY_CURRENT_USER,key)!=ERROR_SUCCESS){RegCloseKey(key);return 4;}
    struct Cleanup {
        HKEY key; std::wstring name;
        ~Cleanup(){RegOverridePredefKey(HKEY_CURRENT_USER,nullptr);RegCloseKey(key);RegDeleteTreeW(HKEY_CURRENT_USER,name.c_str());}
    } cleanup{key,key_name};

    const fs::path directory=argv[1],root=argv[2],manifest=root/L"org.stillbar.media.json";
    assert(!prepared_at(manifest));
    assert(configure_at(directory,manifest,true)==ERROR_SUCCESS && !fs::exists(manifest));
    assert(configure_at(directory,manifest,false)==ERROR_SUCCESS && prepared_at(manifest));
    assert(owned_by(manifest,directory));
    assert(read_config(manifest).find("chrome-extension://"+utf8(STILLBAR_BROWSER_EXTENSION_ID)+"/")!=std::string::npos);
    const auto chrome_manifest=root/L"Chrome"/L"org.stillbar.media.json";
    assert(!prepared_at(chrome_manifest,chrome));
    assert(configure_at(directory,chrome_manifest,true,chrome)==ERROR_SUCCESS && !fs::exists(chrome_manifest));
    assert(configure_at(directory,chrome_manifest,false,chrome)==ERROR_SUCCESS);
    assert(prepared_at(chrome_manifest,chrome) && !prepared_at(chrome_manifest,yandex));
    assert(prepared_at(manifest,yandex) && !prepared_at(manifest,chrome));
    assert(read_config(chrome_manifest).find("Stillbar.ChromeHost.exe")!=std::string::npos);
    assert(read_config(chrome_manifest).find("chrome-extension://"+utf8(STILLBAR_BROWSER_EXTENSION_ID)+"/")!=std::string::npos);
    const auto chrome_file=chrome_manifest.parent_path()/L"Extension"/L"page.js";
    assert(unpacked_ready(directory,chrome_manifest,chrome));
    assert(!unpacked_ready(directory/L"other",chrome_manifest,chrome));
    std::ofstream(chrome_file)<<"old";
    assert(!unpacked_ready(directory,chrome_manifest,chrome));
    assert(configure_at(directory,chrome_manifest,true,chrome)==ERROR_SUCCESS);
    assert(read_config(chrome_file)==read_config(directory/L"browser-extension"/L"page.js"));
    const auto host=staged_host(directory/L"Stillbar.BrowserHost.exe",chrome_manifest.parent_path(),chrome);
    std::ofstream(host)<<"incomplete";
    assert(!unpacked_ready(directory,chrome_manifest,chrome));
    assert(configure_at(directory,chrome_manifest,true,chrome)==ERROR_SUCCESS);
    assert(unpacked_ready(directory,chrome_manifest,chrome));
    assert(read_config(host)==read_config(directory/L"Stillbar.BrowserHost.exe"));
    assert(disable_at(chrome_manifest,false,chrome)==ERROR_SUCCESS && prepared_at(manifest));
    assert(configure_at(directory,chrome_manifest,true,chrome)==ERROR_SUCCESS && !prepared_at(chrome_manifest,chrome));
    assert(configure_at(directory,chrome_manifest,false,chrome)==ERROR_SUCCESS);
    assert(remove_owned_at(directory/L"other",chrome_manifest,false,chrome)==ERROR_SUCCESS && prepared_at(chrome_manifest,chrome));
    const auto file=root/L"Extension"/L"page.js";
    std::ofstream(file)<<"outdated";
    assert(configure_at(directory/L"other",manifest,true)==ERROR_SUCCESS && read_config(file)=="outdated");
    const auto locked=CreateFileW((root/L"Extension"/L"popup.js").c_str(),GENERIC_READ,FILE_SHARE_READ,
                                  nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    assert(locked!=INVALID_HANDLE_VALUE);
    const auto failed=configure_at(directory,manifest,true);
    CloseHandle(locked);
    assert(failed!=ERROR_SUCCESS && read_config(file)=="outdated" && prepared_at(manifest));
    assert(configure_at(directory,manifest,true)==ERROR_SUCCESS);
    for(auto name:extension_files)
        assert(read_config(root/L"Extension"/name)==read_config(directory/L"browser-extension"/name));
    assert(remove_owned_at(directory/L"other",manifest,false)==ERROR_SUCCESS && prepared_at(manifest));
    assert(disable_at(manifest,false)==ERROR_SUCCESS && !prepared_at(manifest));
    assert(configure_at(directory,manifest,true)==ERROR_SUCCESS && !prepared_at(manifest));
    assert(prepare_at(directory,manifest)==ERROR_SUCCESS);
    assert(remove_owned_at(directory,manifest,false)==ERROR_SUCCESS && !prepared_at(manifest));
    assert(prepared_at(chrome_manifest,chrome));
    assert(remove_owned_at(directory,chrome_manifest,false,chrome)==ERROR_SUCCESS && !prepared_at(chrome_manifest,chrome));
    assert(!fs::exists(chrome_manifest));
    assert(!fs::exists(manifest));
    const auto store=root/L"store"/L"native.json";
    assert(prepare_at(directory,store,L"abcdefghijklmnopabcdefghijklmnop",false)==ERROR_SUCCESS);
    assert(read_config(store).find("chrome-extension://abcdefghijklmnopabcdefghijklmnop/")!=std::string::npos);
    assert(!fs::exists(store.parent_path()/L"Extension"));
    assert(disable_at(store,false)==ERROR_SUCCESS);
    std::puts("PASS: isolated setup, refresh, rollback, opt-out, ownership and removal");
}
