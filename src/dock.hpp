#pragma once
#include "desktop.hpp"
#include <dwmapi.h>
#include <array>

namespace islands::dock {
using Bars=std::array<HWND,8>;

inline bool requested(const Settings& display){
    return display.behavior.dock && display.mode==AppearanceMode::islands && display.behavior.hide!=edge;
}

// Only release space reserved by a bottom taskbar. A second appbar (or a
// custom work area) must keep its own reservation, including on the sides.
inline bool can_extend(const MONITORINFOEXW& mi,const RECT& bar){
    const auto& r=mi.rcMonitor;
    return mi.szDevice[0] && bar.bottom==r.bottom && bar.top==mi.rcWork.bottom &&
        bar.left<=mi.rcWork.left && bar.right>=mi.rcWork.right &&
        bar.top>r.top && bar.bottom-bar.top>=16 && bar.bottom-bar.top<=(r.bottom-r.top)/3;
}
inline bool fits(const RECT& visible,const RECT& work){
    return std::abs(visible.left-work.left)<=2 && std::abs(visible.top-work.top)<=2 &&
           std::abs(visible.right-work.right)<=2 && std::abs(visible.bottom-work.bottom)<=2;
}
// Only resize an already maximized window whose visible frame matches
// the old work area. Keep the invisible border and its normal placement.
struct Resize {
    HMONITOR monitor;
    RECT before,after;
    static BOOL CALLBACK visit(HWND w,LPARAM data) noexcept {
        const auto& change=*reinterpret_cast<const Resize*>(data);
        if(!IsWindowVisible(w) || IsIconic(w) || !IsZoomed(w) ||
           MonitorFromWindow(w,MONITOR_DEFAULTTONULL)!=change.monitor ||
           (GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return TRUE;
        DWORD cloaked=0;
        RECT frame{},window{};
        if(FAILED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) || cloaked ||
           FAILED(DwmGetWindowAttribute(w,DWMWA_EXTENDED_FRAME_BOUNDS,&frame,sizeof(frame))) ||
           !fits(frame,change.before) || !GetWindowRect(w,&window))return TRUE;
        const auto height=window.bottom-window.top+change.after.bottom-frame.bottom;
        if(height>0 && IsZoomed(w) && !IsIconic(w))
            SetWindowPos(w,nullptr,0,0,window.right-window.left,height,
                         SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_ASYNCWINDOWPOS);
        return TRUE;
    }
    void apply()const noexcept {EnumWindows(visit,reinterpret_cast<LPARAM>(this));}
};

// The worker owns these temporary rectangles. No settings are written to
// the user's Windows profile. Broadcasting a settings change here makes
// Explorer immediately reclaim the strip on Windows 11.
class Layout {
    struct Reservation {
        HMONITOR monitor=nullptr;
        MONITORINFOEXW original{};
        RECT expanded{};
        HWND last_active=nullptr;
        bool current(MONITORINFOEXW& mi)const noexcept {
            mi.cbSize=sizeof(mi);
            return monitor && GetMonitorInfoW(monitor,&mi) && !_wcsicmp(mi.szDevice,original.szDevice) &&
                EqualRect(&mi.rcMonitor,&original.rcMonitor);
        }
        bool set(RECT from,RECT to)const noexcept {
            if(!SystemParametersInfoW(SPI_SETWORKAREA,0,&to,0))return false;
            MONITORINFOEXW check{};
            if(!current(check) || !EqualRect(&to,&check.rcWork))return false;
            Resize{monitor,from,to}.apply();
            return true;
        }
        bool owned()noexcept {
            MONITORINFOEXW mi{};
            if(!current(mi) || mi.rcWork.bottom!=expanded.bottom || mi.rcWork.top>=original.rcWork.bottom)return false;
            // Sidebars and top appbars can reserve new space while we own the bottom.
            expanded=mi.rcWork;
            const auto bottom=original.rcWork.bottom;
            original.rcWork=mi.rcWork;
            original.rcWork.bottom=bottom;
            return true;
        }
        bool release()noexcept {
            if(owned() && !set(expanded,original.rcWork))return false;
            monitor=nullptr;
            return true;
        }
        void foreground(HWND w)noexcept {
            if(w==last_active)return;
            last_active=w;
            if(!w)return;
            const Resize change{monitor,original.rcWork,expanded};
            Resize::visit(w,reinterpret_cast<LPARAM>(&change));
        }
    };
    std::array<Reservation,std::tuple_size_v<Bars>> held_{};
    bool valid_target(const Bars& targets,const Reservation& slot)const noexcept {
        for(const auto window:targets)if(window && (window_class_is(window,L"Shell_TrayWnd") || window_class_is(window,L"Shell_SecondaryTrayWnd")) &&
            MonitorFromWindow(window,MONITOR_DEFAULTTONULL)==slot.monitor)return true;
        return false;
    }
public:
    Layout()=default;
    Layout(const Layout&)=delete;
    Layout& operator=(const Layout&)=delete;
    ~Layout(){reset();}
    void reset()noexcept {
        for(auto& slot:held_)if(slot.monitor)slot.release();
    }
    unsigned update(const Bars& targets)noexcept {
        for(auto& slot:held_)if(slot.monitor){
            if(!slot.owned())slot.monitor=nullptr;
            else if(!valid_target(targets,slot))slot.release();
            else slot.foreground(GetForegroundWindow());
        }
        for(const auto w:targets){
            if(!w || (!window_class_is(w,L"Shell_TrayWnd") && !window_class_is(w,L"Shell_SecondaryTrayWnd")))continue;
            const auto monitor=MonitorFromWindow(w,MONITOR_DEFAULTTONULL);
            if(!monitor || std::any_of(held_.begin(),held_.end(),[&](const auto& item){return item.monitor==monitor;}))continue;
            const auto info=monitor_info(w);RECT rect{};
            if(!GetWindowRect(w,&rect) || !can_extend(info,rect))continue;
            for(auto& slot:held_)if(!slot.monitor){
                slot={monitor,info,info.rcWork,GetForegroundWindow()};
                slot.expanded.bottom=info.rcMonitor.bottom;
                if(!slot.set(info.rcWork,slot.expanded))slot.release();
                break;
            }
        }
        return static_cast<unsigned>(std::count_if(held_.begin(),held_.end(),[](const auto& item){return item.monitor!=nullptr;}));
    }
};
}
