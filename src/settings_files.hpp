#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
#include <string_view>

namespace islands::profiles {
namespace fs=std::filesystem;

// Read a staged copy, not a file that may change between validation and import.
inline bool recognizable(const fs::path& file) {
    constexpr const wchar_t* keys[]{
        L"Radius", L"Inset", L"Opacity", L"AnimationMs", L"Advanced", L"Mode",
        L"CompactBackground", L"PlayerOutline", L"BatteryBackground", L"PopupBlur", L"PopupOpacity",
        L"PopupRadius", L"PopupOutline", L"PopupVisualizer", L"PopupGap", L"IslandBlur",
        L"AppsAutoSize", L"AppsWidth", L"Radius0", L"Radius1", L"Radius2",
        L"Opacity0", L"Opacity1", L"Opacity2"
    };
    bool found=false;
    const auto check=[&](const wchar_t* section,const wchar_t* name){
        wchar_t number[24]{};
        const auto n=GetPrivateProfileStringW(section,name,L"",number,ARRAYSIZE(number),file.c_str());
        if(!n)return true;
        if(n>10 || std::wstring_view(number).find_first_not_of(L"0123456789")!=std::wstring_view::npos)return false;
        found=true;
        return true;
    };
    for(auto key:keys)if(!check(L"Appearance",key))return false;
    return check(L"Window",L"Width") && check(L"Window",L"Height") && found;
}

inline DWORD import_file(const fs::path& source,const fs::path& current) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if(!GetFileAttributesExW(source.c_str(),GetFileExInfoStandard,&info))return GetLastError();
    if((info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || info.nFileSizeHigh || info.nFileSizeLow>1024*1024)
        return ERROR_INVALID_DATA;
    const auto dir=current.parent_path();
    const auto backup=dir/L"settings.before-import.ini";
    const auto pending=dir/(L".stillbar-import-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if(!CreateDirectoryW(pending.c_str(),nullptr))return GetLastError();
    const auto incoming=pending/L"settings.ini",previous=pending/L"previous.ini";
    struct Cleanup {
        const fs::path &incoming,&previous,&pending;
        ~Cleanup(){DeleteFileW(incoming.c_str());DeleteFileW(previous.c_str());RemoveDirectoryW(pending.c_str());}
    } cleanup{incoming,previous,pending};
    if(!CopyFileW(source.c_str(),incoming.c_str(),TRUE))return GetLastError();
    if(!SetFileAttributesW(incoming.c_str(),FILE_ATTRIBUTE_NORMAL))return GetLastError();
    if(!recognizable(incoming))return ERROR_INVALID_DATA;

    const auto attrs=GetFileAttributesW(current.c_str());
    const bool exists=attrs!=INVALID_FILE_ATTRIBUTES;
    if(!exists){
        const DWORD error=GetLastError();
        if(error!=ERROR_FILE_NOT_FOUND)return error;
    }
    if(exists){
        if(attrs&(FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))return ERROR_ACCESS_DENIED;
        if(!CopyFileW(current.c_str(),previous.c_str(),TRUE) ||
           !MoveFileExW(previous.c_str(),backup.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING))
            return GetLastError();
    }
    if(!MoveFileExW(incoming.c_str(),current.c_str(),MOVEFILE_WRITE_THROUGH|(exists?MOVEFILE_REPLACE_EXISTING:0)))
        return GetLastError();
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,current.c_str());
    return ERROR_SUCCESS;
}
}
