#pragma once
#include "protocol.hpp"
#include <string>
#include <vector>

namespace islands {
inline std::vector<HWND> taskbars(){
    std::vector<HWND> out;
    if(auto hwnd=FindWindowW(L"Shell_TrayWnd",nullptr))out.push_back(hwnd);
    for(HWND w=nullptr;(w=FindWindowExW(nullptr,w,L"Shell_SecondaryTrayWnd",nullptr));)out.push_back(w);
    return out;
}
inline MONITORINFOEXW monitor_info(HWND window){
    MONITORINFOEXW mi{};mi.cbSize=sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi);
    return mi;
}
inline bool window_class_is(HWND window,const wchar_t* type){
    wchar_t name[128]{};
    return window && GetClassNameW(window,name,128) && !wcscmp(name,type);
}
inline bool fullscreen(HWND foreground, const RECT& bounds){
    RECT r{};
    if(!foreground || IsIconic(foreground) || window_class_is(foreground,L"Progman") ||
       window_class_is(foreground,L"WorkerW") || window_class_is(foreground,L"Shell_TrayWnd") ||
       window_class_is(foreground,L"Shell_SecondaryTrayWnd") || !GetWindowRect(foreground,&r))return false;
    if(IsZoomed(foreground) && (GetWindowLongPtrW(foreground,GWL_STYLE)&WS_CAPTION))return false;
    return r.left<=bounds.left && r.top<=bounds.top && r.right>=bounds.right && r.bottom>=bounds.bottom;
}
inline std::wstring process_name(HWND w){
    DWORD pid=0;GetWindowThreadProcessId(w,&pid);
    const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return {};
    wchar_t path[1024]{};DWORD n=ARRAYSIZE(path);
    const bool ok=QueryFullProcessImageNameW(process,0,path,&n)!=FALSE;CloseHandle(process);
    if(!ok)return {};
    const auto slash=wcsrchr(path,L'\\');return slash?slash+1:path;
}
inline COLORREF strip_color(Number color,bool dark){
    switch(color){
    case 1:return RGB(250,250,253);
    case 2:return RGB(30,32,38);
    case 3:return RGB(92,175,255);
    case 4:return RGB(154,126,250);
    default:return dark?RGB(227,232,246):RGB(64,68,82);
    }
}

inline Settings appearance(Settings value, const wchar_t* device){
    auto& b=value.behavior;
    for(const auto& d:value.displays)if(d.profile && device && !_wcsicmp(device,d.device))b.profile=d.profile-1;
    b=resolve(b,value.on_battery!=0);
    if(b.profile!=personal || b.hide==together || b.hide==separate)value.mode=AppearanceMode::islands;
    if(b.profile==gaming || (b.saver && value.on_battery)){
        value.animation_ms=value.island_blur=value.popup_blur=value.popup_visualizer=0;
    }
    if(b.theme>=glass && b.theme<=clear_glass){
        constexpr double alphas[]{.9,.45,.76,.93,.12};
        constexpr unsigned blurs[]{24,24,42,18,0};
        value.popup_opacity=value.opacity=alphas[b.theme];
        if(!(b.profile==gaming || (b.saver && value.on_battery)))value.popup_blur=value.island_blur=blurs[b.theme];
    }
    return value;
}
}
