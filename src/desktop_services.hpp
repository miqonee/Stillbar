#pragma once
#include "audio_meter.hpp"
#include "config.hpp"
#include "desktop.hpp"
#include "browser_target.hpp"
#include <propkey.h>
#include <appmodel.h>
#include <wincodec.h>
#include <fstream>
#include <tuple>
#include <future>

namespace islands {
using Microsoft::WRL::ComPtr;
inline COLORREF wallpaper_color(){
    wchar_t path[2048]{};
    if(!SystemParametersInfoW(SPI_GETDESKWALLPAPER,ARRAYSIZE(path),path,0) || !*path)return GetSysColor(COLOR_DESKTOP);
    ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICBitmapScaler> scaler;ComPtr<IWICFormatConverter> pixels;
    BYTE pixel[4]{};
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateDecoderFromFilename(path,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(factory->CreateBitmapScaler(&scaler)) ||
       FAILED(scaler->Initialize(frame.Get(),1,1,WICBitmapInterpolationModeFant)) ||
       FAILED(factory->CreateFormatConverter(&pixels)) ||
       FAILED(pixels->Initialize(scaler.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) ||
       FAILED(pixels->CopyPixels(nullptr,4,sizeof(pixel),pixel)))return GetSysColor(COLOR_DESKTOP);
    return RGB(pixel[2],pixel[1],pixel[0]);
}

inline std::filesystem::path lyrics_path(){return std::filesystem::path(program_path()).parent_path()/L"Lyrics";}
struct Lyrics {
    std::wstring track;
    std::vector<Line> lines;
    void update(const wchar_t* artist,const wchar_t* title,LONG position,LiveState& live){
        std::wstring key=artist;
        if(!key.empty())key+=L" - ";key+=title;
        for(auto& c:key)if(c<32 || wcschr(L"<>:\"/\\|?*",c))c=L'_';
        if(key!=track){
            track=key;lines.clear();
            if(!key.empty() && key.size()<240){
                std::ifstream file(lyrics_path()/(key+L".lrc"),std::ios::binary);
                if(file){
                    std::string bytes(256*1024,0);file.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));bytes.resize(static_cast<std::size_t>(file.gcount()));
                    if(bytes.starts_with("\xef\xbb\xbf"))bytes.erase(0,3);
                    std::wstring text(bytes.size(),0);
                    const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),static_cast<int>(bytes.size()),text.data(),static_cast<int>(text.size()));
                    text.resize(n);lines=parse_lyrics(text);
                }
            }
        }
        const auto next=std::upper_bound(lines.begin(),lines.end(),position,[](LONG ms,const Line& line){return ms<line.ms;});
        wcsncpy_s(live.lyric,next==lines.begin()?L"":std::prev(next)->text.c_str(),_TRUNCATE);
        wcsncpy_s(live.next_lyric,next==lines.end()?L"":next->text.c_str(),_TRUNCATE);
    }
};
struct SystemEvents {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IAudioEndpointVolume> sound,mic;
    std::wstring output_id,input_id;
    int volume=-1,microphone=-1,power=-1,brightness=-1,remaining=0;
    HKL keyboard=nullptr;
    ULONGLONG last_device=0;
    LiveState live{};
    void notify(const std::wstring& message,LONG level=-1,NoticeKind kind=NoticeKind::general){
        wcsncpy_s(live.alert,message.c_str(),_TRUNCATE);live.level=level;live.notice_kind=kind;
        live.until=GetTickCount64()+1900;
    }
    void refresh(EDataFlow flow,ComPtr<IAudioEndpointVolume>& endpoint,std::wstring& id,
                 bool read_volume,bool alerts){
        ComPtr<IMMDevice> device;
        if(!devices || FAILED(devices->GetDefaultAudioEndpoint(flow,eMultimedia,&device))){endpoint.Reset();id.clear();return;}
        LPWSTR name=nullptr;if(FAILED(device->GetId(&name)))return;
        std::wstring current=name;CoTaskMemFree(name);
        if(current==id && (endpoint || !read_volume))return;
        const bool changed=!id.empty() && id!=current;
        endpoint.Reset();id=current;
        if(!read_volume)return;
        if(FAILED(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(endpoint.GetAddressOf()))))return;
        if(flow!=eRender)return;
        volume=-1;
        if(!changed || !alerts)return;
        ComPtr<IPropertyStore> store;
        if(FAILED(device->OpenPropertyStore(STGM_READ,&store)))return;
        constexpr PROPERTYKEY friendly{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
        PROPVARIANT prop{};std::wstring title=L"Устройство воспроизведения";
        if(SUCCEEDED(store->GetValue(friendly,&prop)) && prop.vt==VT_LPWSTR && prop.pwszVal)title=prop.pwszVal;
        PropVariantClear(&prop);
        constexpr PROPERTYKEY life=INIT_PKEY_Devices_BatteryLife;
        int percent=-1;
        if(SUCCEEDED(store->GetValue(life,&prop)) && prop.vt==VT_UI1 && prop.bVal<=100)percent=prop.bVal;
        PropVariantClear(&prop);notify(title,percent);
    }
    void sample(LONG delta,bool alerts,bool show_mute){
        const auto now=GetTickCount64();
        const bool read_volume=alerts || show_mute || delta;
        if(now-last_device>=1250 || !last_device || delta){
            last_device=now;
            if(!devices)CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices));
            refresh(eRender,sound,output_id,read_volume,alerts);
            if(alerts)refresh(eCapture,mic,input_id,true,true);
        }
        if(!read_volume)return;
        float value=0;BOOL mute=FALSE;
        if(sound && SUCCEEDED(sound->GetMasterVolumeLevelScalar(&value)) && SUCCEEDED(sound->GetMute(&mute))){
            remaining+=std::clamp<LONG>(delta,-12000,12000);
            const auto steps=remaining/WHEEL_DELTA;remaining%=WHEEL_DELTA;
            if(steps){
                const float changed=std::clamp(value+static_cast<float>(steps)*.02f,0.f,1.f);
                if(SUCCEEDED(sound->SetMasterVolumeLevelScalar(changed,nullptr)))value=changed;
            }
            const int percent=static_cast<int>(std::lround(100.f*value));
            if(steps || (alerts && volume>=0 && (volume!=percent || mute!=live.muted)))notify(mute?L"Звук выключен":L"Громкость",percent);
            volume=percent;live.muted=mute;
        }
        if(!alerts)return;
        if(mic && SUCCEEDED(mic->GetMute(&mute))){
            if(microphone>=0 && microphone!=mute)notify(mute?L"Микрофон выключен":L"Микрофон включён");
            microphone=mute;
        }
        SYSTEM_POWER_STATUS status{};
        if(GetSystemPowerStatus(&status) && status.ACLineStatus<2){
            if(power>=0 && status.ACLineStatus!=power)notify(status.ACLineStatus?L"Питание от сети":L"Работа от батареи",status.BatteryLifePercent<=100?status.BatteryLifePercent:-1);
            power=status.ACLineStatus;
        }
        const auto layout=GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(),nullptr));
        if(keyboard && layout && keyboard!=layout){
            wchar_t label[LOCALE_NAME_MAX_LENGTH]{};
            if(LCIDToLocaleName(LOWORD(reinterpret_cast<UINT_PTR>(layout)),label,ARRAYSIZE(label),0))
                notify(L"Раскладка   "+std::wstring(label),-1,NoticeKind::keyboard_layout);
        }
        keyboard=layout;
    }
};

inline bool open_playing_window(const wchar_t* app,const wchar_t* title){
    if(!*app)return false;
    if(const auto browser=browser_bridge(app)){
        COPYDATASTRUCT info{0x53424D31,static_cast<DWORD>((wcslen(title)+1)*sizeof(wchar_t)),const_cast<wchar_t*>(title)};
        for(HWND host=nullptr;(host=FindWindowExW(HWND_MESSAGE,host,browser->window_class,nullptr));){
            DWORD_PTR opened=0;
            if(SendMessageTimeoutW(host,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&info),SMTO_ABORTIFHUNG,300,&opened) && opened)return true;
        }
        return false;
    }
    struct Search{std::wstring file,id;HWND found;};
    Search search{chrome_session(app)?L"chrome.exe":std::filesystem::path(app).filename().wstring(),app,nullptr};
    EnumWindows([](HWND w,LPARAM arg)->BOOL{
        auto& query=*reinterpret_cast<Search*>(arg);
        if(!IsWindowVisible(w) || GetWindow(w,GW_OWNER))return TRUE;
        if(_wcsicmp(process_name(w).c_str(),query.file.c_str())){
            DWORD pid=0;GetWindowThreadProcessId(w,&pid);
            auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return TRUE;
            wchar_t id[256]{};UINT32 n=ARRAYSIZE(id);auto result=GetApplicationUserModelId(process,&n,id);CloseHandle(process);
            if(result!=ERROR_SUCCESS || _wcsicmp(id,query.id.c_str()))return TRUE;
        }
        query.found=w;return FALSE;
    },reinterpret_cast<LPARAM>(&search));
    if(!search.found)return false;
    if(IsIconic(search.found))ShowWindowAsync(search.found,SW_RESTORE);
    return SetForegroundWindow(search.found)!=FALSE;
}
}
