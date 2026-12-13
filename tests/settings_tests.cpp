#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "config.hpp"
#include "desktop.hpp"
#include <cassert>
#include <iostream>

using namespace islands;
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
    combinations();
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{},theme[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH,folder));
    assert(GetTempFileNameW(folder,L"STB",0,path));
    assert(GetTempFileNameW(folder,L"STB",0,theme));
    assert(WritePrivateProfileStringW(L"Appearance",L"Radius",L"21",path));
    auto s=load_settings(path);
    assert(s.battery_background==1);
    assert(s.radius==21 && s.behavior.hide==stationary && s.mode==AppearanceMode::player_only);
    s.behavior.hide=separate;s.behavior.theme=glass;s.behavior.tray=contextual;s.behavior.spectrum=2;
    s.behavior.alpha=95;s.behavior.thickness=0;s.behavior.duration=480;
    wcscpy_s(s.rules,L"editor.exe=2;player.exe=3");wcscpy_s(s.preferred,L"Player.Test");
    wcscpy_s(s.displays[0].device,L"DISPLAY1");s.displays[0].profile=gaming+1;
    wcscpy_s(s.player_device,L"DISPLAY1");
    assert(save_settings(s,path));
    auto reloaded=load_settings(path);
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
    DeleteFileW(path);DeleteFileW(theme);
    std::cout<<"Windows settings tests passed\n";
}
