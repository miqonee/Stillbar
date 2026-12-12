#pragma once
#include "logitech_battery.hpp"
#include <windows.h>
#include <setupapi.h>
#include <propkey.h>
extern "C" {
#include <hidsdi.h>
}

namespace islands::peripherals::logitech {
struct Handle {
    HANDLE value;
    explicit Handle(HANDLE h):value(h){}
    Handle(const Handle&)=delete;
    ~Handle(){if(value && value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};

// A separate, shared handle to the vendor collection leaves input handling
// to Windows. Only the small set of queries above can write an output report.
class Channel {
    HANDLE device_;
    Handle event_{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    ULONGLONG limit_;
    bool transfer(Report& report,bool write,ULONGLONG deadline)const{
        if(!event_.value || GetTickCount64()>=deadline)return false;
        OVERLAPPED io{};io.hEvent=event_.value;
        DWORD size=0;
        const auto started=write?WriteFile(device_,report.data(),sizeof(report),&size,&io):
                                 ReadFile(device_,report.data(),sizeof(report),&size,&io);
        if(!started){
            if(GetLastError()!=ERROR_IO_PENDING)return false;
            const auto now=GetTickCount64();
            if(now>=deadline || !GetOverlappedResultEx(device_,&io,&size,static_cast<DWORD>(deadline-now),FALSE)){
                CancelIoEx(device_,&io);
                GetOverlappedResult(device_,&io,&size,TRUE); // drain before releasing the buffer
                return false;
            }
        }
        return size==sizeof(report);
    }
public:
    Channel(HANDLE device,ULONGLONG limit):device_(device),limit_(limit){}
    std::optional<Report> operator()(Report request)const{
        const auto deadline=std::min(limit_,GetTickCount64()+160);
        if(!transfer(request,true,deadline))return {};
        Report reply{};
        while(transfer(reply,false,deadline)){
            if(matches(reply,request))return reply;
            if(rejected(reply,request))break;
        }
        return {};
    }
};

inline Byte slots(HANDLE device){
    HIDD_ATTRIBUTES id{};id.Size=sizeof(id);
    if(!HidD_GetAttributes(device,&id) || id.VendorID!=0x046d || !receiver_slots(id.ProductID))return 0;
    PHIDP_PREPARSED_DATA data=nullptr;
    if(!HidD_GetPreparsedData(device,&data))return 0;
    HIDP_CAPS caps{};
    const auto status=HidP_GetCaps(data,&caps);
    HidD_FreePreparsedData(data);
    if(status!=HIDP_STATUS_SUCCESS || caps.UsagePage!=0xff00 || caps.Usage!=2 ||
       caps.InputReportByteLength!=sizeof(Report) || caps.OutputReportByteLength!=sizeof(Report))return 0;
    return receiver_slots(id.ProductID);
}
inline std::wstring model_name(const std::string& model){
    wchar_t name[64]{};
    const auto count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,model.data(),static_cast<int>(model.size()),name,ARRAYSIZE(name));
    return count?std::wstring(name,count):L"Logitech";
}
inline void read_receivers(Inventory& devices){
    const auto limit=GetTickCount64()+2000;
    GUID hid{};HidD_GetHidGuid(&hid);
    struct List {
        HDEVINFO value;
        ~List(){if(value!=INVALID_HANDLE_VALUE)SetupDiDestroyDeviceInfoList(value);}
    } list{SetupDiGetClassDevsW(&hid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE)};
    if(list.value==INVALID_HANDLE_VALUE)return;
    for(DWORD i=0;GetTickCount64()<limit;++i){
        SP_DEVICE_INTERFACE_DATA item{};item.cbSize=sizeof(item);
        if(!SetupDiEnumDeviceInterfaces(list.value,nullptr,&hid,i,&item))break;
        DWORD size=0;
        SetupDiGetDeviceInterfaceDetailW(list.value,&item,nullptr,0,&size,nullptr);
        if(size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || size>65536)continue;
        std::vector<unsigned char> bytes(size);
        auto detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(bytes.data());
        detail->cbSize=sizeof(*detail);
        SP_DEVINFO_DATA info{};info.cbSize=sizeof(info);
        if(!SetupDiGetDeviceInterfaceDetailW(list.value,&item,detail,size,nullptr,&info))continue;
        const auto path=detail->DevicePath;
        constexpr wchar_t prefix[]=L"\\\\?\\HID#VID_046D&PID_";
        if(_wcsnicmp(path,prefix,ARRAYSIZE(prefix)-1))continue;
        Byte count=0;
        {
            const Handle properties(CreateFileW(path,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr));
            if(properties.value==INVALID_HANDLE_VALUE || !(count=slots(properties.value)))continue;
        }
        // If Windows already supplies charge for this container, prefer it.
        constexpr DEVPROPKEY key=INIT_PKEY_Devices_ContainerId;
        GUID container{};DEVPROPTYPE type{};wchar_t id[40]{};
        if(SetupDiGetDevicePropertyW(list.value,&info,&key,&type,reinterpret_cast<BYTE*>(&container),
                                     sizeof(container),nullptr,0) && type==DEVPROP_TYPE_GUID &&
           StringFromGUID2(container,id,ARRAYSIZE(id))){
            const auto found=devices.find(id);
            if(found!=devices.end() && found->second.logitech && valid(found->second.level.percent))continue;
        }
        const Handle device(CreateFileW(path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                                        nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr));
        if(device.value==INVALID_HANDLE_VALUE)continue;
        if(slots(device.value)!=count)continue;
        Channel channel(device.value,limit);
        for(Byte slot=1;slot<=count && GetTickCount64()<limit;++slot){
            const auto reading=query(channel,slot,static_cast<Byte>(GetTickCount64()));
            if(!valid(reading.percent))continue;
            auto& device_info=devices[std::wstring(path)+L"#"+std::to_wstring(slot)];
            device_info.logitech=true;
            device_info.name=model_name(reading.name);
            device_info.level={reading.percent,reading.kind};
            classify(device_info,device_info.name);
        }
    }
}
}
