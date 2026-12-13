#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "config.hpp"
#include "settings_files.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;

static void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
static std::string contents(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    require(in.good(),"Cannot read test file");
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static void verify(const fs::path& path) {
    const auto s=islands::load_settings(path.wstring());
    require(s.radius==19 && s.advanced && static_cast<int>(s.mode)==1,"Appearance changed");
    require(islands::opacity_percent(s.opacity)==29 && islands::opacity_percent(s.opacities[0])==57 &&
        islands::opacity_percent(s.opacities[1])==58 && islands::opacity_percent(s.popup_opacity)==58,"Opacity changed");
    require(s.popup_visualizer && !s.apps_autosize && s.apps_width==672,"Display options changed");
    require(GetPrivateProfileIntW(L"Window",L"Width",0,path.c_str())==832 &&
        GetPrivateProfileIntW(L"Window",L"Height",0,path.c_str())==681,"Window size changed");
    require(contents(path).find("PreserveMe=42")!=std::string::npos,"Unknown key lost");
}

int wmain(int argc,wchar_t** argv) try {
    if(argc!=2)return 2;
    for(int n=0;n<=100;++n)require(islands::opacity_percent(n/100.)==n,"Rounding error");
    const auto dir=fs::absolute(argv[1])/L"Старая версия";
    require(fs::create_directories(dir),"Expected a fresh directory");
    const auto current=dir/L"settings.ini",src=dir/L"other.ini",backup=dir/L"settings.before-import.ini";
    std::ofstream(current)<<"[Appearance]\nMode=1\nRadius=19\nOpacity=29\nOpacity0=57\nOpacity1=58\n"
        "PopupOpacity=58\nAdvanced=1\nPopupVisualizer=1\nAppsAutoSize=0\nAppsWidth=672\n"
        "[Window]\nWidth=832\nHeight=681\n[Future]\nPreserveMe=42\n";
    verify(current);
    require(islands::save_settings(islands::load_settings(current.wstring()),current.wstring()),"Save failed");
    verify(current);
    const auto original=contents(current);
    using islands::profiles::import_file;
    for(const auto input:{"","[Other]\nX=4\n","[Appearance]\nOpacity=oops\nRadius=22\n","[Appearance]\nBatteryBackground=oops\nRadius=22\n"}){
        std::ofstream(src)<<input;
        require(import_file(src,current)==ERROR_INVALID_DATA && contents(current)==original,"Bad import replaced settings");
    }
    std::ofstream(src)<<"[Appearance]\nRadius=17\nOpacity=74\nBatteryBackground=0\n";
    const auto imported=contents(src);
    require(import_file(src,current)==ERROR_SUCCESS && contents(backup)==original && contents(current)==imported,"Import failed");
    require(islands::load_settings(current.wstring()).radius==17,"Old profile cached after import");
    require(!islands::load_settings(current.wstring()).battery_background,"Battery background changed after import");
    const HANDLE lock=CreateFileW(backup.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(lock!=INVALID_HANDLE_VALUE,"Cannot lock backup");
    const auto result=import_file(backup,current);
    CloseHandle(lock);
    require(result!=ERROR_SUCCESS && contents(current)==imported && contents(backup)==original,"Locked backup not protected");
    require(import_file(backup,current)==ERROR_SUCCESS && contents(backup)==imported && contents(current)==original,"Cannot restore backup");
    verify(current);
    const auto fresh=dir/L"fresh"/L"settings.ini";
    fs::create_directory(fresh.parent_path());
    require(import_file(current,fresh)==ERROR_SUCCESS && contents(fresh)==original,"Fresh import failed");
    verify(fresh);
    std::cout<<"PASS: settings round trip, precision, import, backup, recovery and failed writes\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
