#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "config.hpp"
#include "desktop.hpp"
#include <cassert>
#include <iostream>

using namespace islands;
int main(){
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{},theme[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH,folder));
    assert(GetTempFileNameW(folder,L"STB",0,path));
    assert(GetTempFileNameW(folder,L"STB",0,theme));
    assert(WritePrivateProfileStringW(L"Appearance",L"Radius",L"21",path));
    auto s=load_settings(path);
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
    DeleteFileW(path);DeleteFileW(theme);
    std::cout<<"Windows settings tests passed\n";
}
