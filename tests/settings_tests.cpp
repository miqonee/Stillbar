#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "config.hpp"
#include "desktop.hpp"
#include "dock.hpp"
#include "taskbar_region.hpp"
#include <cassert>
#include <iostream>

using namespace islands;
static void input_regions(){
    const auto bar=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,0,0,1200,72,nullptr,nullptr,nullptr,nullptr);
    assert(bar);
    motion::BarRegion shape;shape.width=1200;shape.height=72;shape.bottom=6;
    shape.include(0,0,64,1.5);shape.include(1,340,460,1.5);shape.include(2,796,800,1.5);
    motion::TaskbarRegion region;
    auto dst=CreateRectRgn(0,0,0,0);
    assert(dst);
    for(bool plain:{false,true}){
        if(plain)assert(SetWindowRgn(bar,CreateRectRgn(0,0,1200,72),FALSE));
        region.update(bar,shape,1);
        assert(region.active() && GetWindowRgn(bar,dst)==COMPLEXREGION);
        assert(PtInRegion(dst,50,30) && PtInRegion(dst,600,30) && PtInRegion(dst,1199,30));
        assert(!PtInRegion(dst,1050,30) && PtInRegion(dst,1050,71));
        auto folded=shape;folded.spans[1]={};
        region.update(bar,folded,2);
        assert(GetWindowRgn(bar,dst)==COMPLEXREGION && !PtInRegion(dst,600,30));
        region.restore();
        assert(GetWindowRgn(bar,dst)==(plain?SIMPLEREGION:ERROR));
    }
    region.update(bar,shape,4);
    assert(SetWindowRgn(bar,CreateRectRgn(0,0,500,60),FALSE));
    region.restore();region.update(bar,shape,5);
    assert(!region.active() && GetWindowRgn(bar,dst)==SIMPLEREGION && !PtInRegion(dst,580,30));
    DeleteObject(dst);DestroyWindow(bar);
    std::cout<<"PASS: click-through, scaling, restoration and third-party window regions\n";
}
static void dock_layout(){
    Settings s;s.mode=AppearanceMode::islands;
    assert(!dock::requested(s));
    s.behavior.dock=1;
    assert(dock::requested(appearance(s,nullptr)));
    s.behavior.hide=edge;
    assert(!dock::requested(appearance(s,nullptr)));
    s.behavior.hide=stationary;
    for(auto m:{AppearanceMode::windows,AppearanceMode::player_only}){
        s.mode=m;
        assert(!dock::requested(appearance(s,nullptr)));
    }
    MONITORINFOEXW primary{};wcscpy_s(primary.szDevice,L"DISPLAY1");
    primary.rcMonitor={0,0,2560,1600};primary.rcWork={0,0,2560,1528};
    assert(dock::can_extend(primary,{0,1528,2560,1600}));
    assert(!dock::can_extend(primary,{0,1598,2560,1670}));
    assert(!dock::can_extend(primary,{0,0,2560,72}));
    assert(dock::fits({0,0,2560,1528},primary.rcWork));
    assert(!dock::fits({0,0,1280,1528},primary.rcWork));
    assert(!dock::fits({0,0,2560,1600},primary.rcWork));
    primary.rcWork.bottom=1480;
    assert(!dock::can_extend(primary,{0,1528,2560,1600}));
    MONITORINFOEXW left{};wcscpy_s(left.szDevice,L"DISPLAY5");
    left.rcMonitor={-2560,0,0,1440};left.rcWork={-2520,40,0,1392};
    assert(dock::can_extend(left,{-2560,1392,0,1440}));
    assert(!dock::can_extend(left,{-2560,1392,-1000,1440}));
    std::cout<<"PASS: island overlay only, bottom taskbar, external reservations and maximized frame bounds\n";
}
static void screens(){
    const auto primary=LR"(\\.\DISPLAY1)",secondary=LR"(\\.\DISPLAY5)";
    Settings s;
    std::vector<MonitorTarget> screens{{secondary,false},{primary,true}};
    assert(player_monitor(s,screens)==1);
    assert(player_monitor(s,{{secondary,false}})==-1);
    assert(player_monitor(s,{})==-1);
    wcscpy_s(s.player_device,secondary);
    assert(player_monitor(s,screens)==0);
    assert(player_monitor(s,{{primary,true}})==0);
    assert(set_monitor_profile(s,secondary,music+1));
    assert(set_monitor_profile(s,primary,minimal+1));
    assert(appearance(s,secondary).behavior.profile==music && appearance(s,primary).behavior.profile==minimal);
    s.behavior.primary_only=1;
    assert(player_monitor(s,screens)==1 && !monitor_enabled(s,secondary,false));
    assert(monitor_enabled(s,primary,true) && !monitor_enabled(s,L"",true));
    std::swap(screens[0],screens[1]);
    assert(player_monitor(s,screens)==0);
    screens[1].primary=true;screens[0].primary=false;
    assert(player_monitor(s,screens)==1 && !monitor_enabled(s,primary,false));
    s.behavior.primary_only=0;screens[1].primary=false;screens[0].primary=true;
    assert(set_monitor_profile(s,secondary,monitor_off));
    assert(player_monitor(s,screens)==0 && !monitor_enabled(s,secondary,false));
    assert(set_monitor_profile(s,primary,monitor_off));
    assert(player_monitor(s,screens)==-1);
    assert(set_monitor_profile(s,primary,0));
    assert(monitor_enabled(s,primary,true));
    assert(!set_monitor_profile(s,L"",music+1) && !set_monitor_profile(s,primary,monitor_off+1));
    Settings full;
    for(int i=0;i<8;++i)assert(set_monitor_profile(full,(L"DISPLAY"+std::to_wstring(i)).c_str(),music+1));
    assert(!set_monitor_profile(full,L"NEW",1) && monitor_profile(full,L"DISPLAY0")==music+1);
    // Both monitors have the same physical width. A secondary peer reporting
    // (0,0) must not win the primary when scale and height disagree.
    assert(taskbar_match_cost(2560,48,1,96,2560,48,false)<taskbar_match_cost(2560,48,1,144,2560,72,true));
    assert(taskbar_match_cost(1706.67,48,1.5,144,2560,72,false)<taskbar_match_cost(1706.67,48,1.5,96,2560,48,true));
    assert(taskbar_match_cost(2560,48,1,96,2560,48,true)<taskbar_match_cost(2560,48,1,96,2560,48,false));
    MONITORINFOEXW mi{};mi.rcMonitor={-2560,0,0,1440};wcscpy_s(mi.szDevice,secondary);
    assert(monitor_label(mi,96)==L"Слева · 2560 × 1440 · 100% · DISPLAY5");
    mi.dwFlags=MONITORINFOF_PRIMARY;mi.rcMonitor={0,0,2560,1600};wcscpy_s(mi.szDevice,primary);
    assert(monitor_label(mi,144)==L"Основной · 2560 × 1600 · 150% · DISPLAY1");
    std::cout<<"PASS: monitor choice, reordered and missing displays, primary change, opt-out and mixed DPI\n";
}
static void combinations(){
    Settings s;
    s.mode=AppearanceMode::islands;
    s.behavior.hide=separate;s.behavior.tray=contextual; // 0.8.0 INI
    select_mode(s,AppearanceMode::windows);
    assert(s.behavior.hide==stationary && minimal_clock(appearance(s,nullptr).behavior));
    select_hide(s,edge);
    assert(appearance(s,nullptr).mode==AppearanceMode::windows && appearance(s,nullptr).behavior.hide==edge);
    select_clock(s,false);select_hide(s,separate);
    assert(s.mode==AppearanceMode::islands && !minimal_clock(s.behavior));
    select_clock(s,true);assert(s.behavior.tray==contextual);
    select_mode(s,AppearanceMode::player_only);
    assert(s.behavior.hide==stationary && minimal_clock(s.behavior));
    s.behavior.profile=work;
    assert(appearance(s,nullptr).mode==AppearanceMode::islands);
    select_mode(s,AppearanceMode::player_only);
    assert(appearance(s,nullptr).mode==AppearanceMode::player_only);
    s.behavior.profile=work;
    select_clock(s,false);
    assert(!minimal_clock(appearance(s,nullptr).behavior) && s.behavior.apps==pinned);
    for(Number p=personal;p<=presentation;++p){
        s.behavior.profile=p;
        select_mode(s,AppearanceMode::windows);
        s.behavior.profile=p;
        auto actual=appearance(s,nullptr);
        assert(actual.mode==AppearanceMode::windows && !actual.behavior.mini && !actual.compact_background);
        assert(!actual.behavior.magnet && !actual.behavior.shadow && !actual.behavior.left && !actual.behavior.right);
    }
}
int main(){
    dock_layout();
    screens();
    input_regions();
    combinations();
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{},theme[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH,folder));
    assert(GetTempFileNameW(folder,L"STB",0,path));
    assert(GetTempFileNameW(folder,L"STB",0,theme));
    assert(WritePrivateProfileStringW(L"Appearance",L"Radius",L"21",path));
    auto s=load_settings(path);
    assert(s.battery_background==1);
    assert(!s.behavior.tray_maximized_only);
    assert(s.behavior.magnet_level==effect_standard && s.behavior.glint_level==effect_standard);
    assert(WritePrivateProfileStringW(L"Behavior",L"Magnet",L"1",path));
    const auto legacy=load_settings(path).behavior;
    assert(legacy.magnet_level==effect_maximum && legacy.glint_level==effect_standard);
    assert(WritePrivateProfileStringW(L"Behavior",L"Glint",L"1",path));
    assert(load_settings(path).behavior.glint_level==effect_maximum);
    assert(WritePrivateProfileStringW(L"Behavior",L"GlintLevel",L"99",path));
    assert(load_settings(path).behavior.glint_level==effect_standard);
    s.behavior.magnet=1;s.behavior.magnet_level=effect_minimum;
    s.behavior.glint=0;s.behavior.glint_level=effect_maximum;
    assert(s.behavior.widget_effect==widget_off);
    assert(!s.behavior.dock);s.behavior.dock=1;
    s.behavior.widget_effect=widget_particles;
    assert(s.radius==21 && s.behavior.hide==stationary && s.mode==AppearanceMode::player_only);
    s.behavior.hide=separate;s.behavior.theme=glass;s.behavior.spectrum=2;
    select_tray(s.behavior,side_clock,true);s.behavior.player=side;
    select_clock(s,false);assert(conditional_tray(s.behavior) && s.behavior.tray==side);
    select_clock(s,true);assert(s.behavior.tray==side_clock);
    select_hide(s,together);assert(!conditional_tray(s.behavior));
    select_hide(s,separate);assert(conditional_tray(s.behavior) && s.behavior.tray==side_clock);
    s.behavior.alpha=95;s.behavior.thickness=0;s.behavior.duration=480;
    wcscpy_s(s.rules,L"editor.exe=2;player.exe=3");wcscpy_s(s.preferred,L"Player.Test");
    wcscpy_s(s.displays[0].device,L"DISPLAY1");s.displays[0].profile=gaming+1;
    wcscpy_s(s.player_device,L"DISPLAY1");
    assert(save_settings(s,path));
    auto reloaded=load_settings(path);
    assert(conditional_tray(reloaded.behavior) && edge_clock(reloaded.behavior));
    assert(WritePrivateProfileStringW(L"Behavior",L"TrayMaximizedOnly",L"2",path));
    assert(!load_settings(path).behavior.tray_maximized_only);
    assert(WritePrivateProfileStringW(L"Behavior",L"TrayMaximizedOnly",L"1",path));
    assert(reloaded.behavior==s.behavior && !wcscmp(reloaded.rules,s.rules));
    assert(!wcscmp(reloaded.preferred,s.preferred) && !wcscmp(reloaded.player_device,s.player_device));
    auto game=appearance(reloaded,L"DISPLAY1");
    assert(game.behavior.profile==gaming && !game.animation_ms && !game.popup_blur);
    auto other=appearance(reloaded,L"DISPLAY2");
    assert(other.behavior.profile==personal && other.mode==AppearanceMode::islands && other.opacity==.45);
    reloaded.behavior.hide=edge;
    assert(appearance(reloaded,L"DISPLAY1").behavior.hide==edge);
    assert(save_settings(reloaded,theme,true));
    auto imported=load_settings(theme,true);
    assert(!imported.behavior.tray_maximized_only);
    assert(!imported.behavior.dock);
    assert(imported.behavior.magnet && imported.behavior.magnet_level==effect_minimum);
    assert(!imported.behavior.glint && imported.behavior.glint_level==effect_maximum);
    assert(imported.behavior.widget_effect==widget_particles && !imported.behavior.tint);
    assert(WritePrivateProfileStringW(L"Behavior",L"WidgetEffect",L"3",theme));
    assert(load_settings(theme,true).behavior.widget_effect==widget_off);
    assert(imported.behavior.theme==glass && imported.behavior.spectrum==2 && imported.behavior.hide==stationary);
    assert(!imported.rules[0] && !imported.player_device[0] && !imported.preferred[0]);
    assert(GetPrivateProfileIntW(L"Behavior",L"Hide",999,theme)==999);
    assert(WritePrivateProfileStringW(L"Behavior",L"Hide",L"9999",path));
    assert(load_settings(path).behavior.hide==stationary);
    s.mode=AppearanceMode::windows;s.compact_background=1;
    s.behavior.clock=1;s.behavior.devices=all_devices;s.behavior.alerts=1;
    s.battery_background=0;
    assert(save_settings(s,path));
    const auto native=load_settings(path);
    assert(native.mode==AppearanceMode::windows && native.behavior==s.behavior);
    assert(!native.battery_background && native.popup_outline==s.popup_outline && native.player_outline==s.player_outline);
    for(auto display:{L"DISPLAY1",L"DISPLAY2"}){
        const auto bar=appearance(native,display);
        assert(bar.mode==AppearanceMode::windows && !bar.compact_background);
        assert(bar.behavior.hide==stationary && !bar.behavior.mini);
    }
    assert(appearance(native,L"DISPLAY2").behavior.devices==all_devices);
    assert(save_settings(native,theme,true));
    assert(!load_settings(theme,true).battery_background);
    assert(!load_settings(theme,true).behavior.devices && !load_settings(theme,true).behavior.clock);
    assert(WritePrivateProfileStringW(L"Behavior",L"DeviceBattery",L"42",path));
    assert(WritePrivateProfileStringW(L"Behavior",L"MinimalClock",L"2",path));
    assert(!load_settings(path).behavior.devices && !load_settings(path).behavior.clock);
    s.battery_background=1;
    assert(save_settings(s,path) && load_settings(path).battery_background==1);
    s.behavior.primary_only=1;
    assert(set_monitor_profile(s,L"DISPLAY2",monitor_off));
    assert(save_settings(s,path));
    const auto single=load_settings(path);
    assert(single.behavior.primary_only==1 && monitor_profile(single,L"DISPLAY2")==monitor_off);
    assert(!monitor_enabled(single,L"DISPLAY2",false) && monitor_enabled(single,L"DISPLAY1",true));
    assert(save_settings(single,theme,true) && !load_settings(theme,true).behavior.primary_only);
    DeleteFileW(path);DeleteFileW(theme);
    std::cout<<"Windows settings tests passed\n";
}
