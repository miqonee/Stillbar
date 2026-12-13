#pragma once
#include "audio_meter.hpp"
#include "device_battery.hpp"
#include "logitech_receiver.hpp"
#include <devquery.h>
#include <propkey.h>
#include <future>
#include <chrono>

namespace islands::peripherals {
// Only the controller reads device properties. A single scan joins the
// playback endpoint, its Bluetooth services and HID nodes by container ID.
inline constexpr DEVPROPKEY container_key=INIT_PKEY_Devices_ContainerId;
inline constexpr DEVPROPKEY life_key=INIT_PKEY_Devices_BatteryLife;
inline constexpr DEVPROPKEY bluetooth_life{{0x104ea319,0x6ee2,0x4701,{0xbd,0x47,0x8d,0xdb,0xf4,0x25,0xbb,0xe5}},2};
inline constexpr DEVPROPKEY connected_key=INIT_PKEY_Devices_Connected;
inline constexpr DEVPROPKEY present_key=INIT_PKEY_Devices_Present;
inline constexpr DEVPROPKEY name_key=INIT_PKEY_Devices_FriendlyName;
inline constexpr DEVPROPKEY manufacturer_key=INIT_PKEY_Devices_Manufacturer;
inline constexpr DEVPROPKEY hardware_key=INIT_PKEY_Devices_HardwareIds;
inline constexpr DEVPROPKEY category_key=INIT_PKEY_Devices_CategoryIds;
inline constexpr DEVPROPKEY friendly_key{hardware_key.fmtid,14};
inline constexpr DEVPROPKEY vendor_key{hardware_key.fmtid,13};

inline std::wstring container_name(const GUID& id){
    // The local machine container groups unrelated built-in hardware.
    constexpr GUID system{0,0,0,{0,0,0,0,0,0,0,0xff}};
    if(id==GUID_NULL || id==system)return {};
    wchar_t text[40]{};
    return StringFromGUID2(id,text,ARRAYSIZE(text))?text:L"";
}
inline void read_output(Inventory& result){
    using Microsoft::WRL::ComPtr;
    ComPtr<IMMDeviceEnumerator> audio;ComPtr<IMMDevice> endpoint;ComPtr<IPropertyStore> store;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&audio))) ||
       FAILED(audio->GetDefaultAudioEndpoint(eRender,eMultimedia,&endpoint)) ||
       FAILED(endpoint->OpenPropertyStore(STGM_READ,&store)))return;
    constexpr PROPERTYKEY container=INIT_PKEY_Devices_ContainerId;
    constexpr PROPERTYKEY name{friendly_key.fmtid,friendly_key.pid};
    constexpr PROPERTYKEY battery=INIT_PKEY_Devices_BatteryLife;
    PROPVARIANT value{};
    std::wstring id;
    if(SUCCEEDED(store->GetValue(container,&value)) && value.vt==VT_CLSID && value.puuid)
        id=container_name(*value.puuid);
    else if(value.vt==VT_LPWSTR && value.pwszVal){
        GUID group{};
        if(SUCCEEDED(IIDFromString(value.pwszVal,&group)))id=container_name(group);
    }
    PropVariantClear(&value);
    auto& output=result[id.empty()?L"default-output":id];
    output.output=true;output.level.kind=Kind::headphones;
    if(SUCCEEDED(store->GetValue(name,&value)) && value.vt==VT_LPWSTR && value.pwszVal)output.name=value.pwszVal;
    PropVariantClear(&value);
    if(SUCCEEDED(store->GetValue(battery,&value))){
        if(value.vt==VT_UI1 && valid(value.bVal))output.level.percent=value.bVal;
        else if(value.vt==VT_UI4 && value.ulVal<=100)output.level.percent=static_cast<int>(value.ulVal);
    }
    PropVariantClear(&value);
    classify(output,output.name);
}

struct Properties {
    const DEV_OBJECT& object;
    const DEVPROPERTY* get(const DEVPROPKEY& key)const{
        for(ULONG i=0;i<object.cPropertyCount;++i){
            const auto& p=object.pProperties[i];
            if(p.CompKey.Key==key && p.Buffer && p.BufferSize)return &p;
        }
        return nullptr;
    }
    bool absent(const DEVPROPKEY& key)const{
        const auto p=get(key);
        return p && p->Type==DEVPROP_TYPE_BOOLEAN && *static_cast<const DEVPROP_BOOLEAN*>(p->Buffer)==DEVPROP_FALSE;
    }
    int percent(const DEVPROPKEY& key)const{
        const auto p=get(key);if(!p)return -1;
        unsigned value=0;
        if(p->Type==DEVPROP_TYPE_BYTE && p->BufferSize==1)value=*static_cast<const BYTE*>(p->Buffer);
        else if(p->Type==DEVPROP_TYPE_UINT32 && p->BufferSize==sizeof(value))memcpy(&value,p->Buffer,sizeof(value));
        else return -1;
        return value<=100?static_cast<int>(value):-1;
    }
    std::wstring text(const DEVPROPKEY& key)const{
        const auto p=get(key);
        if(!p || (p->Type!=DEVPROP_TYPE_STRING && p->Type!=DEVPROP_TYPE_STRING_LIST))return {};
        std::wstring s(static_cast<const wchar_t*>(p->Buffer),std::min<std::size_t>(p->BufferSize/sizeof(wchar_t),2048));
        while(!s.empty() && !s.back())s.pop_back();
        std::replace(s.begin(),s.end(),L'\0',L' ');
        return s;
    }
    std::wstring container()const{
        GUID value{};
        if(object.ObjectType==DevObjectTypeDeviceContainer){
            if(!object.pszObjectId || FAILED(IIDFromString(object.pszObjectId,&value)))return {};
        }else{
            const auto p=get(container_key);
            if(!p || p->Type!=DEVPROP_TYPE_GUID || p->BufferSize!=sizeof(value))return {};
            memcpy(&value,p->Buffer,sizeof(value));
        }
        return container_name(value);
    }
    void merge(Inventory& result,Number filter)const{
        const bool group=object.ObjectType==DevObjectTypeDeviceContainer;
        if(!group && absent(present_key))return;
        const auto id=container();if(id.empty())return;
        if(!(filter&logitech_devices) && !result.contains(id))return;
        auto& device=result[id];
        if(group && absent(connected_key)){device.connected=false;return;}
        if(!device.connected)return;
        const auto name=text(group?name_key:friendly_key);
        if(device.name.empty() || (group && !name.empty()))device.name=name;
        classify(device,name+L" "+text(group?manufacturer_key:vendor_key)+L" "+
                 text(group?category_key:hardware_key)+L" "+(object.pszObjectId?object.pszObjectId:L""));
        if(!valid(device.level.percent)){
            const auto life=percent(life_key);
            device.level.percent=valid(life)?life:percent(bluetooth_life);
        }
    }
};
inline void read_containers(Inventory& result,Number filter){
    // Delay loading keeps this optional feature independent of startup.
    struct Library {
        HMODULE module=LoadLibraryExW(L"api-ms-win-devices-query-l1-1-0.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        ~Library(){if(module)FreeLibrary(module);}
    } library;
    if(!library.module)return;
    const auto get=reinterpret_cast<decltype(&DevGetObjects)>(GetProcAddress(library.module,"DevGetObjects"));
    const auto release=reinterpret_cast<decltype(&DevFreeObjects)>(GetProcAddress(library.module,"DevFreeObjects"));
    if(!get || !release)return;
    for(auto type:{DevObjectTypeDeviceContainer,DevObjectTypeDevice}){
        const bool group=type==DevObjectTypeDeviceContainer;
        const DEVPROPCOMPKEY keys[]{
            {container_key,DEVPROP_STORE_SYSTEM,nullptr},{life_key,DEVPROP_STORE_SYSTEM,nullptr},
            {bluetooth_life,DEVPROP_STORE_SYSTEM,nullptr},{group?name_key:friendly_key,DEVPROP_STORE_SYSTEM,nullptr},
            {group?manufacturer_key:vendor_key,DEVPROP_STORE_SYSTEM,nullptr},
            {group?connected_key:present_key,DEVPROP_STORE_SYSTEM,nullptr},
            {group?category_key:hardware_key,DEVPROP_STORE_SYSTEM,nullptr}
        };
        ULONG count=0;const DEV_OBJECT* objects=nullptr;
        if(FAILED(get(type,DevQueryFlagLocalize,ARRAYSIZE(keys),keys,0,nullptr,&count,&objects)) || !objects)continue;
        struct Results {
            ULONG count;const DEV_OBJECT* objects;decltype(&DevFreeObjects) free_objects;
            ~Results(){free_objects(count,objects);}
        } held{count,objects,release};
        for(ULONG i=0;i<count;++i)Properties{objects[i]}.merge(result,filter);
    }
}
struct Scan {
    std::vector<Device> devices;
    bool headset_offline=false;
};
inline Scan scan(Number filter){
    if(!filter)return {};
    struct Apartment {
        HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
    } apartment;
    Inventory inventory;
    if(SUCCEEDED(apartment.result))read_output(inventory);
    Scan result;
    if((filter&logitech_devices) || !inventory.empty()){
        read_containers(inventory,filter);
        logitech::read_receivers(inventory,filter,result.headset_offline);
    }
    result.devices=select(inventory,filter);
    return result;
}

// Only one job at a time. Discard late results after a disconnect, a change
// of filter or disabling Stillbar. The worker owns no window or shared memory.
class Monitor {
    std::future<Scan> pending_;
    Number filter_=0,requested_=0;
    ULONGLONG next_=0;
    bool reset_=false;
public:
    Levels levels{};
    std::wstring description;
    void invalidate(bool clear=false){requested_=0;next_=0;reset_=reset_ || clear;}
    bool update(Number filter,ULONGLONG now) {
        using namespace std::chrono_literals;
        bool changed=false;
        if(filter_!=filter || reset_){
            reset_=false;
            filter_=filter;invalidate();levels={};changed=true;
            description=filter?L"Проверяю подключённые устройства…":L"";
        }
        if(pending_.valid() && pending_.wait_for(0ms)==std::future_status::ready){
            Scan result;
            try{result=pending_.get();}catch(...){}
            if(requested_ && requested_==filter){
                levels={};description.clear();changed=true;
                const auto& devices=result.devices;
                for(std::size_t i=0;i<devices.size();++i){
                    const auto& item=devices[i];levels[i]=item.level;
                    if(i)description+=L"\r\n";
                    auto name=item.name.empty()?(item.output?L"Аудиоустройство":L"Logitech"):item.name;
                    for(auto& ch:name)if(ch<32)ch=L' ';
                    if(name.size()>38)name=name.substr(0,37)+L"…";
                    description+=std::to_wstring(item.level.percent)+L"%   "+name;
                }
                if(result.headset_offline){
                    // Waking the headset does not reconnect its USB receiver,
                    // so Windows may not issue WM_DEVICECHANGE.
                    next_=now+10000;
                    if(devices.size()<levels.size()){
                        if(!description.empty())description+=L"\r\n";
                        description+=L"PRO X 2 LIGHTSPEED · Приёмник подключён. Включите наушники.";
                    }
                }
                if(description.empty())description=L"Нет данных о заряде. Проверьте подключение. Некоторые устройства не передают уровень в процентах.";
            }
        }
        if(filter && !pending_.valid() && now>=next_){
            requested_=filter;next_=now+30000;
            try{pending_=std::async(std::launch::async,scan,filter);}
            catch(...){description=L"Не удалось опросить устройства. Повторю через 30 секунд.";changed=true;}
        }
        return changed;
    }
};
}
