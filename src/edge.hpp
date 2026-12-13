#pragma once
#include "config.hpp"
#include "modern_ui.hpp"
#include "desktop.hpp"
#include <shellapi.h>

namespace islands {
// Only acquire the Windows setting when it was off. The guard outlives the
// controller, so a crash does not strand the desktop in auto-hide mode.
class EdgeMode {
    DWORD owner_=0;
    HANDLE guard_=nullptr;
    static UINT state(){
        APPBARDATA data{};data.cbSize=sizeof(data);
        return static_cast<UINT>(SHAppBarMessage(ABM_GETSTATE,&data));
    }
    static bool change(bool enable){
        if(!FindWindowW(L"Shell_TrayWnd",nullptr))return false;
        APPBARDATA data{};data.cbSize=sizeof(data);
        data.lParam=(state() & ~static_cast<UINT>(ABS_AUTOHIDE)) | (enable?ABS_AUTOHIDE:0);
        SHAppBarMessage(ABM_SETSTATE,&data);
        for(int attempt=0;attempt<10;++attempt){
            if(enabled()==enable)return true;
            Sleep(20);
        }
        return false;
    }
    // Import and backup can replace settings.ini while the guard owns auto-hide.
    // Keep ownership local to this running installation, outside the profile.
    static std::wstring recovery_path(){
        return (std::filesystem::path(program_path()).parent_path()/L"Stillbar.recovery.ini").wstring();
    }
    static DWORD marker(){return GetPrivateProfileIntW(L"Recovery",L"EdgeOwner",0,recovery_path().c_str());}
    static bool mark(DWORD pid){return WritePrivateProfileStringW(L"Recovery",L"EdgeOwner",pid?std::to_wstring(pid).c_str():nullptr,recovery_path().c_str())!=FALSE;}
    static bool recover(DWORD pid){
        if(!pid || marker()!=pid)return true;
        if(!FindWindowW(L"Shell_TrayWnd",nullptr))return false;
        if(enabled() && !change(false))return false;
        return mark(0);
    }
public:
    static bool enabled(){return (state()&ABS_AUTOHIDE)!=0;}
    static int watch(DWORD pid){
        if(!pid || pid==GetCurrentProcessId())return 1;
        if(auto controller=OpenProcess(SYNCHRONIZE,FALSE,pid)){
            const auto done=WaitForSingleObject(controller,INFINITE);CloseHandle(controller);
            if(done!=WAIT_OBJECT_0)return 1;
        }else if(GetLastError()!=ERROR_INVALID_PARAMETER)return 1;
        for(int i=0;i<60;++i){if(recover(pid))return 0;Sleep(500);}
        return 1;
    }
    static void repair(){
        const auto pid=marker();
        if(!pid)return;
        if(auto process=OpenProcess(SYNCHRONIZE,FALSE,pid)){
            const auto ended=WaitForSingleObject(process,0)==WAIT_OBJECT_0;CloseHandle(process);if(!ended)return;
        }else if(GetLastError()!=ERROR_INVALID_PARAMETER)return;
        recover(pid);
    }
    bool acquire(){
        if(enabled())return true;
        if(owner_)return false; // Another application or the user opted out.
        if(guard_ && WaitForSingleObject(guard_,0)==WAIT_OBJECT_0){CloseHandle(guard_);guard_=nullptr;}
        if(!guard_){
            auto command=L"\""+program_path()+L"\" --guard="+std::to_wstring(GetCurrentProcessId());
            STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION info{};
            if(!CreateProcessW(program_path().c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&info))return false;
            CloseHandle(info.hThread);guard_=info.hProcess;
        }
        if(WaitForSingleObject(guard_,0)!=WAIT_TIMEOUT || !mark(GetCurrentProcessId()) || marker()!=GetCurrentProcessId())return false;
        owner_=GetCurrentProcessId();
        if(change(true))return true;
        release();return false;
    }
    bool release(){
        if(!owner_ || recover(owner_)){owner_=0;return true;}
        return false;
    }
    ~EdgeMode(){release();if(guard_)CloseHandle(guard_);}
};

// A click-through, non-activating visual only. Windows still owns the edge.
class EdgeIndicators {
    std::vector<HWND> windows_;
public:
    void clear(){for(const auto w:windows_)if(w)DestroyWindow(w);windows_.clear();}
    ~EdgeIndicators(){clear();}
    void update(const Settings& settings,bool dark,LONG progress,LONG accent){
        if(!settings.behavior.thickness || !settings.behavior.alpha || !EdgeMode::enabled()){clear();return;}
        auto bars=taskbars();
        if(windows_.size()!=bars.size()){clear();windows_.resize(bars.size());}
        for(std::size_t i=0;i<bars.size();++i){
            const auto bar=bars[i];auto& w=windows_[i];
            const auto mi=monitor_info(bar);
            const auto b=appearance(settings,mi.szDevice).behavior;
            const auto screen=mi.rcMonitor;RECT rect{};
            if(!monitor_enabled(settings,mi.szDevice,(mi.dwFlags&MONITORINFOF_PRIMARY)!=0) ||
               !b.thickness || !GetWindowRect(bar,&rect) || screen.bottom-rect.top>6 || fullscreen(GetForegroundWindow(),screen)){
                if(w)ShowWindow(w,SW_HIDE);continue;
            }
            if(!w)w=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOPMOST,
                L"STATIC",nullptr,WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!w)continue;
            const int width=MulDiv(b.length,GetDpiForWindow(bar),96),height=MulDiv(b.thickness,GetDpiForWindow(bar),96);
            const auto dc=GetDC(nullptr),memory=CreateCompatibleDC(dc);
            const auto bmp=CreateCompatibleBitmap(dc,width,height);const auto old=SelectObject(memory,bmp);
            constexpr COLORREF key=RGB(1,2,3);
            modern::fill(memory,{0,0,width,height},key);
            const auto base=strip_color(b.color,dark);
            modern::rounded(memory,{0,0,width,height},height,base,base);
            if(b.progress && progress>0){
                const auto ink=accent?static_cast<COLORREF>(accent):RGB(53,155,245);
                modern::rounded(memory,{0,0,MulDiv(width,progress,1000),height},height,ink,ink);
            }
            POINT origin{},pos{(screen.left+screen.right-width)/2,screen.bottom-height-1};SIZE size{width,height};
            BLENDFUNCTION blend{AC_SRC_OVER,0,static_cast<BYTE>(b.alpha*255/100),0};
            UpdateLayeredWindow(w,dc,&pos,&size,memory,&origin,key,&blend,ULW_COLORKEY|ULW_ALPHA);
            ShowWindow(w,SW_SHOWNOACTIVATE);SelectObject(memory,old);DeleteObject(bmp);DeleteDC(memory);ReleaseDC(nullptr,dc);
        }
    }
};
}
