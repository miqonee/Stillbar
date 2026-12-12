#pragma once
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <filesystem>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "browser_extension_id.hpp"
#include "browser_store.hpp"
#include "browser_target.hpp"

namespace islands::browser {
inline std::filesystem::path manifest_path(const Target& browser=yandex){
    wchar_t path[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path)))return {};
    auto root=std::filesystem::path(path)/L"Stillbar"/L"Browser";
    if(browser.chrome)root/=L"Chrome";
    return root/L"org.stillbar.media.json";
}
inline std::filesystem::path extension_path(const Target& browser=yandex){const auto manifest=manifest_path(browser);return manifest.empty()?std::filesystem::path{}:manifest.parent_path()/L"Extension";}
inline std::string utf8(const std::wstring& value){const int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);if(!size)return {};std::string result(size,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),result.data(),size,nullptr,nullptr);return result;}
inline std::string json_string(const std::wstring& value){std::string result="\"";for(const unsigned char c:utf8(value)){if(c=='\\' || c=='\"')result+='\\';if(c<32)return {};result+=static_cast<char>(c);}return result+'\"';}
inline bool prepared_at(const std::filesystem::path& path,const Target& browser=yandex){const auto manifest=path.wstring();if(manifest.empty())return false;wchar_t actual[32768]{};DWORD size=sizeof(actual);return RegGetValueW(HKEY_CURRENT_USER,browser.registry,nullptr,RRF_RT_REG_SZ,nullptr,actual,&size)==ERROR_SUCCESS && _wcsicmp(actual,manifest.c_str())==0;}
inline bool prepared(const Target& browser=yandex){return prepared_at(manifest_path(browser),browser);}
inline bool connected(const Target& browser=yandex){const auto event=OpenEventW(SYNCHRONIZE,FALSE,browser.connected);if(!event)return false;const bool result=WaitForSingleObject(event,0)==WAIT_OBJECT_0;CloseHandle(event);return result;}
inline constexpr const wchar_t* extension_files[]{
    L"manifest.json", L"background.js", L"content.js", L"page.js", L"popup.html", L"popup.js", L"icon128.png"
};
inline std::string read_config(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if(!file)return {};
    return {std::istreambuf_iterator<char>(file),{}};
}
inline bool owned_by(const std::filesystem::path& manifest, const std::filesystem::path& directory) {
    const auto owner=read_config(manifest.parent_path()/L"owner.txt");
    return !owner.empty() && owner==utf8(directory.wstring());
}
inline std::filesystem::path staged_host(const std::filesystem::path& host,const std::filesystem::path& root,
                                         const Target& browser){
    const auto stamp=std::to_wstring(std::filesystem::last_write_time(host).time_since_epoch().count());
    return root/L"Host"/stamp/browser.host;
}
// The registry can outlive a manual portable upgrade or an incomplete copy.
// Detect missing or outdated files without writing anything just by opening Settings.
inline bool unpacked_ready(const std::filesystem::path& directory,const std::filesystem::path& manifest,
                           const Target& browser){
    namespace fs=std::filesystem;
    try{
        if(!prepared_at(manifest,browser) || !owned_by(manifest,directory))return false;
        const auto root=manifest.parent_path(),host=directory/L"Stillbar.BrowserHost.exe";
        const auto target=staged_host(host,root,browser);
        if(!fs::is_regular_file(target) || fs::file_size(target)!=fs::file_size(host) ||
           read_config(manifest).find(json_string(target.wstring()))==std::string::npos)return false;
        for(const auto file:extension_files){
            const auto installed=root/L"Extension"/file;
            if(!fs::is_regular_file(installed) || fs::file_size(installed)!=fs::file_size(directory/L"browser-extension"/file))return false;
        }
        return read_config(root/L"Extension"/L"manifest.json")==read_config(directory/L"browser-extension"/L"manifest.json");
    }catch(const fs::filesystem_error&){return false;}
}
inline LONG prepare_at(const std::filesystem::path& directory,const std::filesystem::path& manifest,
                       std::wstring_view extension_id=STILLBAR_BROWSER_EXTENSION_ID,bool unpacked=true,const Target& browser=yandex) {
    namespace fs=std::filesystem;
    try {
        const auto host=directory/L"Stillbar.BrowserHost.exe",source=directory/L"browser-extension";
        if(manifest.empty() || !fs::is_regular_file(host))return ERROR_FILE_NOT_FOUND;
        for(const auto file:extension_files)if(!fs::is_regular_file(source/file))return ERROR_FILE_NOT_FOUND;
        const auto root=manifest.parent_path(),installed=root/L"Extension";
        const auto target=staged_host(host,root,browser);
        fs::create_directories(target.parent_path());
        if(!fs::exists(target))fs::copy_file(host,target);
        else if(fs::file_size(target)!=fs::file_size(host))fs::copy_file(host,target,fs::copy_options::overwrite_existing);
        const auto expected="{\"name\":\"org.stillbar.media\",\"description\":\"Stillbar Media browser bridge\",\"type\":\"stdio\",\"path\":"+
            json_string(target.wstring())+",\"allowed_origins\":[\"chrome-extension://"+utf8(std::wstring(extension_id))+"/\"]}";
        if(unpacked)fs::create_directories(installed);

        // Keep the path selected in the browser stable. Stage every file first.
        const auto staging=root/(L".pending-"+std::to_wstring(GetCurrentProcessId()));
        if(!fs::create_directory(staging))return ERROR_ALREADY_EXISTS;
        struct StagedFiles {
            fs::path dir;
            struct Change { fs::path incoming,destination,backup; bool existed; };
            std::vector<Change> files;
            size_t applied=0;
            void add(const fs::path& name,const fs::path& destination){
                const auto backup=dir/(name.wstring()+L".previous");
                const bool existed=fs::exists(destination);
                if(existed)fs::copy_file(destination,backup);
                files.push_back({dir/name,destination,backup,existed});
            }
            LONG install(){
                for(const auto& file:files){
                    if(!MoveFileExW(file.incoming.c_str(),file.destination.c_str(),
                                    MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return GetLastError();
                    ++applied;
                }
                return ERROR_SUCCESS;
            }
            ~StagedFiles(){
                bool restored=true;
                while(applied){
                    const auto& file=files[--applied];
                    if(file.existed){
                        if(!MoveFileExW(file.backup.c_str(),file.destination.c_str(),MOVEFILE_REPLACE_EXISTING))restored=false;
                    }else DeleteFileW(file.destination.c_str());
                }
                if(restored){std::error_code ec;fs::remove_all(dir,ec);}
            }
        } changes{staging,{}};
        if(unpacked)for(const auto file:extension_files)fs::copy_file(source/file,staging/file);
        const auto write=[&](const fs::path& name,const std::string& text){
            std::ofstream out(staging/name,std::ios::binary|std::ios::trunc);
            out<<text;out.close();return out.good();
        };
        if(!write(L"manifest",expected) || !write(L"owner",utf8(directory.wstring())))return ERROR_WRITE_FAULT;
        if(unpacked)for(const auto file:extension_files)changes.add(file,installed/file);
        changes.add(L"owner",root/L"owner.txt");
        changes.add(L"manifest",manifest);
        HKEY key=nullptr;
        const auto result=RegCreateKeyExW(HKEY_CURRENT_USER,browser.registry,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr);
        if(result!=ERROR_SUCCESS)return result;
        struct CloseKey{HKEY value;~CloseKey(){RegCloseKey(value);}} close{key};
        if(const auto error=changes.install();error!=ERROR_SUCCESS)return error;
        const auto path=manifest.wstring();
        const auto registered=RegSetValueExW(key,nullptr,0,REG_SZ,reinterpret_cast<const BYTE*>(path.c_str()),
                                            static_cast<DWORD>((path.size()+1)*sizeof(wchar_t)));
        if(registered==ERROR_SUCCESS)changes.applied=0;
        return registered;
    }catch(const fs::filesystem_error& e){return e.code().value();}
    catch(...){return ERROR_WRITE_FAULT;}
}
inline LONG prepare(const std::filesystem::path& directory,const Target& browser=yandex){return prepare_at(directory,manifest_path(browser),STILLBAR_BROWSER_EXTENSION_ID,true,browser);}
inline LONG prepare_store(const std::filesystem::path& directory){return store_available()?prepare_at(directory,manifest_path(),store_extension_id,false):ERROR_NOT_SUPPORTED;}
inline bool uses_store(const std::filesystem::path& manifest){
    return store_available() && read_config(manifest).find("chrome-extension://"+utf8(std::wstring(store_extension_id))+"/")!=std::string::npos;
}
inline LONG configure_at(const std::filesystem::path& directory,const std::filesystem::path& manifest,bool refresh,const Target& browser=yandex) {
    const bool registered=prepared_at(manifest,browser);
    if(refresh && (!registered || !owned_by(manifest,directory)))return ERROR_SUCCESS;
    const bool use_store=!browser.chrome && (registered?uses_store(manifest):store_available());
    if(use_store)return prepare_at(directory,manifest,store_extension_id,false);
    return prepare_at(directory,manifest,STILLBAR_BROWSER_EXTENSION_ID,true,browser);
}
inline LONG configure(const std::filesystem::path& directory,bool refresh) {
    // Setup's checkbox is for Yandex only. Refresh Chrome only on an existing opt-in.
    const auto result=configure_at(directory,manifest_path(),refresh);
    return result==ERROR_SUCCESS?configure_at(directory,manifest_path(chrome),true,chrome):result;
}
inline LONG disable_at(const std::filesystem::path& manifest,bool notify,const Target& browser=yandex){
    if(!prepared_at(manifest,browser))return ERROR_FILE_NOT_FOUND;
    const auto result=RegDeleteKeyW(HKEY_CURRENT_USER,browser.registry);if(result!=ERROR_SUCCESS)return result;
    if(notify)if(const auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,browser.disable)){SetEvent(event);CloseHandle(event);}
    return ERROR_SUCCESS;
}
inline LONG disable(const Target& browser=yandex){return disable_at(manifest_path(browser),true,browser);}
inline LONG remove_owned_at(const std::filesystem::path& directory,const std::filesystem::path& manifest,bool notify,const Target& browser=yandex){
    if(manifest.empty() || !owned_by(manifest,directory) || !prepared_at(manifest,browser))return ERROR_SUCCESS;
    const auto result=disable_at(manifest,notify,browser);
    if(result!=ERROR_SUCCESS)return result;
    DeleteFileW(manifest.c_str());
    DeleteFileW((manifest.parent_path()/L"owner.txt").c_str());
    return ERROR_SUCCESS;
}
inline LONG remove_owned(const std::filesystem::path& directory){
    const auto first=remove_owned_at(directory,manifest_path(),true);
    const auto second=remove_owned_at(directory,manifest_path(chrome),true,chrome);
    return first==ERROR_SUCCESS?second:first;
}
inline std::filesystem::path executable(){
    for(const auto folder:{CSIDL_LOCAL_APPDATA,CSIDL_PROGRAM_FILESX86,CSIDL_PROGRAM_FILES}){wchar_t path[MAX_PATH]{};if(FAILED(SHGetFolderPathW(nullptr,folder,nullptr,SHGFP_TYPE_CURRENT,path)))continue;const auto exe=std::filesystem::path(path)/L"Yandex"/L"YandexBrowser"/L"Application"/L"browser.exe";if(std::filesystem::is_regular_file(exe))return exe;}
    return {};
}
inline bool copy_text(HWND parent,const std::wstring& text){
    if(text.empty())return false;const auto size=(text.size()+1)*sizeof(wchar_t);const auto memory=GlobalAlloc(GMEM_MOVEABLE,size);if(!memory)return false;
    const auto destination=GlobalLock(memory);if(!destination){GlobalFree(memory);return false;}std::memcpy(destination,text.c_str(),size);GlobalUnlock(memory);
    if(!OpenClipboard(parent)){GlobalFree(memory);return false;}bool result=false;
    if(EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,memory))result=true;else GlobalFree(memory);CloseClipboard();return result;
}
inline bool open_extension_page(const Target& browser){
    const auto opened=OpenEventW(EVENT_MODIFY_STATE,FALSE,browser.opened);
    const auto failed=OpenEventW(EVENT_MODIFY_STATE,FALSE,browser.failed);
    if(!opened || !failed){if(opened)CloseHandle(opened);if(failed)CloseHandle(failed);return false;}
    ResetEvent(opened);ResetEvent(failed);CloseHandle(opened);CloseHandle(failed);
    if(const auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,browser.open)){const bool sent=SetEvent(event)!=FALSE;CloseHandle(event);return sent;}
    return false;
}
inline bool event_signalled(const wchar_t* name){const auto event=OpenEventW(SYNCHRONIZE,FALSE,name);if(!event)return false;const bool result=WaitForSingleObject(event,0)==WAIT_OBJECT_0;CloseHandle(event);return result;}
inline bool open_store(HWND parent){const auto browser=executable();const auto url=store_url();if(browser.empty() || url.empty())return false;const auto arguments=L"--new-tab "+url;return reinterpret_cast<INT_PTR>(ShellExecuteW(parent,L"open",browser.c_str(),arguments.c_str(),nullptr,SW_SHOWNORMAL))>32;}
}
