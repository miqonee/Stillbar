#pragma once
#include "browser_target.hpp"
#include <windows.h>
#include <appmodel.h>
#include <shellapi.h>
#include <propsys.h>
#include <propkey.h>
#include <wrl/client.h>

namespace islands {
inline HWND find_source_window(std::wstring_view app,std::wstring_view title){
    if(app.empty() || browser_bridge(app))return nullptr;
    struct Search {
        std::wstring_view app,title;
        HWND found=nullptr;
        SourceMatch match=SourceMatch::none;
        bool track_visible=false;
    } search{app,title};
    EnumWindows([](HWND w,LPARAM arg)->BOOL{
        auto& query=*reinterpret_cast<Search*>(arg);
        if(!IsWindowVisible(w) || GetWindow(w,GW_OWNER))return TRUE;
        Microsoft::WRL::ComPtr<IPropertyStore> store;
        constexpr PROPERTYKEY key=INIT_PKEY_AppUserModel_ID;
        PROPVARIANT value{};
        std::wstring_view window_id;
        if(SUCCEEDED(SHGetPropertyStoreForWindow(w,IID_PPV_ARGS(&store))) &&
           SUCCEEDED(store->GetValue(key,&value)) && value.vt==VT_LPWSTR && value.pwszVal)
            window_id=value.pwszVal;
        wchar_t process_id[256]{},path[1024]{};
        if(query.match!=SourceMatch::window && !application_is(query.app,window_id)){
            DWORD pid=0;GetWindowThreadProcessId(w,&pid);
            if(auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)){
                UINT32 n=ARRAYSIZE(process_id);
                if(GetApplicationUserModelId(process,&n,process_id)!=ERROR_SUCCESS)process_id[0]=0;
                DWORD size=ARRAYSIZE(path);
                if(!QueryFullProcessImageNameW(process,0,path,&size))path[0]=0;
                CloseHandle(process);
            }
        }
        const auto match=source_match(query.app,window_id,process_id,application_name(path));
        PropVariantClear(&value);
        if(match==SourceMatch::none || match<query.match || (match==query.match && query.track_visible))return TRUE;
        bool track_visible=false;
        if(!query.title.empty()){
            wchar_t caption[1024]{};
            const auto length=GetWindowTextW(w,caption,ARRAYSIZE(caption));
            track_visible=length>0 && FindStringOrdinal(FIND_FROMSTART,caption,length,query.title.data(),
                                                        static_cast<int>(query.title.size()),TRUE)>=0;
        }
        if(match>query.match || track_visible){
            query.found=w;query.match=match;query.track_visible=track_visible;
        }
        return match!=SourceMatch::window || (!track_visible && !query.title.empty());
    },reinterpret_cast<LPARAM>(&search));
    return search.found;
}
}
