#pragma once
#include <windows.h>
#include <string>
#include <string_view>

namespace islands::autostart {
inline constexpr wchar_t run_key[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t value_name[]=L"Stillbar";
inline constexpr std::wstring_view suffix=L"\" --background";
inline constexpr size_t max_command=260; // Windows Run value limit, excluding the terminator.

inline std::wstring command(const std::wstring& program) {
    return L"\""+program+std::wstring(suffix);
}

inline bool matches(std::wstring_view value,std::wstring_view program) {
    // Windows paths are normally case insensitive. Stillbar parses its switches literally.
    if(program.empty() || value.size()>max_command || value.size()!=1+program.size()+suffix.size() ||
       value.front()!=L'"' || !value.ends_with(suffix))return false;
    const auto length=static_cast<int>(program.size());
    return CompareStringOrdinal(value.data()+1,length,program.data(),length,TRUE)==CSTR_EQUAL;
}

inline LONG read(HKEY root,const wchar_t* subkey,std::wstring_view program,bool& owned) {
    owned=false;
    wchar_t buffer[max_command+1]{};
    DWORD bytes=sizeof(buffer);
    const auto result=RegGetValueW(root,subkey,value_name,RRF_RT_REG_SZ|RRF_NOEXPAND,nullptr,buffer,&bytes);
    if(result==ERROR_FILE_NOT_FOUND || result==ERROR_PATH_NOT_FOUND ||
       result==ERROR_MORE_DATA || result==ERROR_UNSUPPORTED_TYPE)return ERROR_SUCCESS;
    if(result==ERROR_SUCCESS && bytes>=sizeof(wchar_t) && bytes%sizeof(wchar_t)==0)
        owned=matches({buffer,bytes/sizeof(wchar_t)-1},program);
    return result;
}

inline bool enabled(const std::wstring& program,HKEY root=HKEY_CURRENT_USER) {
    bool owned=false;
    return read(root,run_key,program,owned)==ERROR_SUCCESS && owned;
}

inline LONG set(bool enable,const std::wstring& program,HKEY root=HKEY_CURRENT_USER) {
    if(program.empty())return ERROR_INVALID_NAME;
    HKEY key=nullptr;
    if(enable){
        const auto value=command(program);
        if(value.size()>max_command)return ERROR_FILENAME_EXCED_RANGE;
        auto result=RegCreateKeyExW(root,run_key,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr);
        if(result!=ERROR_SUCCESS)return result;
        result=RegSetValueExW(key,value_name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),
            static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)));
        RegCloseKey(key);
        return result;
    }
    // Another copy may have claimed the entry after this window was opened.
    auto result=RegOpenKeyExW(root,run_key,0,KEY_QUERY_VALUE|KEY_SET_VALUE,&key);
    if(result==ERROR_FILE_NOT_FOUND || result==ERROR_PATH_NOT_FOUND)return ERROR_SUCCESS;
    if(result!=ERROR_SUCCESS)return result;
    bool owned=false;
    result=read(key,nullptr,program,owned);
    if(result==ERROR_SUCCESS && owned)result=RegDeleteValueW(key,value_name);
    RegCloseKey(key);
    return result==ERROR_FILE_NOT_FOUND?ERROR_SUCCESS:result;
}
}
