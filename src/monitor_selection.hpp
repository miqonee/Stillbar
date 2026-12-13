#pragma once
#include "protocol.hpp"
#include <string_view>
#include <vector>

namespace islands {
inline Number monitor_profile(const Settings& settings,const wchar_t* device){
    if(device && *device)for(const auto& rule:settings.displays)
        if(!_wcsicmp(rule.device,device))return rule.profile;
    return 0;
}

inline bool set_monitor_profile(Settings& settings,const wchar_t* device,Number profile){
    if(!device || !*device || wcslen(device)>=ARRAYSIZE(settings.displays[0].device) || profile>monitor_off)return false;
    MonitorRule* slot=nullptr;
    for(auto& rule:settings.displays){
        if(!_wcsicmp(rule.device,device)){slot=&rule;break;}
        if(!slot && (!rule.device[0] || !rule.profile))slot=&rule;
    }
    if(!slot)return false;
    *slot={};
    if(profile){wcscpy_s(slot->device,device);slot->profile=profile;}
    return true;
}

inline bool monitor_enabled(const Settings& settings,const wchar_t* device,bool primary){
    if(!device || !*device)return false;
    if(settings.behavior.primary_only)return primary;
    return monitor_profile(settings,device)!=monitor_off;
}

struct MonitorTarget {std::wstring device;bool primary;};
// A missing primary frame must never hand playback to an arbitrary secondary.
inline int player_monitor(const Settings& settings,const std::vector<MonitorTarget>& targets){
    int primary=-1;
    for(int i=0;i<static_cast<int>(targets.size());++i){
        const auto& item=targets[i];
        if(!monitor_enabled(settings,item.device.c_str(),item.primary))continue;
        if(item.primary)primary=i;
        if(!settings.behavior.primary_only && settings.player_device[0] &&
           !_wcsicmp(item.device.c_str(),settings.player_device))return i;
    }
    return primary;
}

inline std::wstring monitor_label(const MONITORINFOEXW& mi,UINT dpi){
    const auto& r=mi.rcMonitor;
    const wchar_t* position=(mi.dwFlags&MONITORINFOF_PRIMARY)?L"Основной":
        r.right<=0?L"Слева":r.bottom<=0?L"Сверху":r.left>0?L"Справа":r.top>0?L"Снизу":L"Дополнительный";
    std::wstring_view name(mi.szDevice);
    if(name.starts_with(L"\\\\.\\"))name.remove_prefix(4);
    return std::wstring(position)+L" · "+std::to_wstring(r.right-r.left)+L" × "+std::to_wstring(r.bottom-r.top)+
        L" · "+std::to_wstring(MulDiv(dpi?dpi:96,100,96))+L"% · "+std::wstring(name);
}

// A taskbar and its XAML island share the same scale and physical client size.
// Popup automation peers sometimes supply local coordinates on another screen.
inline double taskbar_match_cost(double width,double height,double scale,UINT dpi,LONG pixels,LONG rows,bool same_monitor){
    const double scale_error=std::abs(dpi-96.*scale);
    const double size_error=std::abs(width*scale-pixels)+std::abs(height*scale-rows);
    return scale_error*100.+size_error+(same_monitor?0.:4.);
}
}
