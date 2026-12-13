#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "device_query.hpp"
#include <cassert>
#include <iostream>

using namespace islands;
using namespace islands::peripherals;

static void headset_receiver(){
    using namespace logitech;
    HIDP_CAPS caps{};
    caps.UsagePage=0xffa0;caps.Usage=1;
    caps.InputReportByteLength=caps.OutputReportByteLength=64;
    assert(battery_interface(0x0af7,caps));
    assert(!battery_interface(0xc539,caps) && !battery_interface(0x0af8,caps));
    caps.UsagePage=0xff13;assert(!battery_interface(0x0af7,caps));
    caps.UsagePage=0xffa0;caps.InputReportByteLength=20;
    assert(!battery_interface(0x0af7,caps));
    caps.UsagePage=0xff00;caps.Usage=2;caps.OutputReportByteLength=20;
    assert(battery_interface(0xc539,caps) && !battery_interface(0x0af7,caps));

    Device endpoint;
    assert(!needs_query(pro_x2::product,audio_device,nullptr));
    assert(!needs_query(pro_x2::product,audio_device,&endpoint));
    assert(needs_query(pro_x2::product,logitech_devices,nullptr));
    endpoint.output=true;
    assert(needs_query(pro_x2::product,audio_device,&endpoint));
    assert(!needs_query(0xc539,audio_device,&endpoint));
    assert(!needs_query(pro_x2::product,no_devices,&endpoint));
    endpoint.level.percent=0;
    assert(!needs_query(pro_x2::product,all_devices,&endpoint));
    endpoint.connected=false;endpoint.level.percent=-1;
    assert(!needs_query(pro_x2::product,all_devices,&endpoint));

    Inventory grouped;
    grouped[L"receiver"].output=true;
    merge_headset(grouped,L"receiver",56);
    merge_headset(grouped,L"missing",-1);
    for(const auto filter:{audio_device,logitech_devices,all_devices}){
        const auto selected=select(grouped,filter);
        assert(selected.size()==1 && selected.front().output && selected.front().logitech);
        assert(selected.front().level.kind==Kind::headphones && selected.front().level.percent==56);
    }
    grouped[L"receiver"].output=false;
    assert(select(grouped,audio_device).empty() && select(grouped,logitech_devices).size()==1);
}

template<class T> DEVPROPERTY property(DEVPROPKEY key,DEVPROPTYPE type,T& value){
    return {{key,DEVPROP_STORE_SYSTEM,nullptr},type,sizeof(value),&value};
}
int main(){
    headset_receiver();
    GUID container{0x12345678,1,2,{3,4,5,6,7,8,9,10}};
    const auto id=container_name(container);
    assert(!id.empty() && container_name(GUID_NULL).empty());
    wchar_t name[]=L"Wireless headphones";
    DEVPROP_BOOLEAN connected=DEVPROP_TRUE,present=DEVPROP_TRUE;
    DEVPROPERTY group_data[]{
        property(name_key,DEVPROP_TYPE_STRING,name),
        property(connected_key,DEVPROP_TYPE_BOOLEAN,connected)
    };
    const DEV_OBJECT group{DevObjectTypeDeviceContainer,id.c_str(),ARRAYSIZE(group_data),group_data};
    BYTE level=69;
    unsigned life=255;
    wchar_t hardware[]=L"BTHENUM\0VID&0002046D\0\0";
    DEVPROPERTY data[]{
        property(container_key,DEVPROP_TYPE_GUID,container),
        property(bluetooth_life,DEVPROP_TYPE_BYTE,level),
        property(life_key,DEVPROP_TYPE_UINT32,life),
        property(hardware_key,DEVPROP_TYPE_STRING_LIST,hardware),
        property(present_key,DEVPROP_TYPE_BOOLEAN,present)
    };
    const DEV_OBJECT node{DevObjectTypeDevice,L"Service",ARRAYSIZE(data),data};
    const auto read=[&](Number mode,bool output=true){
        Inventory found;
        if(output)found[id].output=true;
        Properties{group}.merge(found,mode);
        Properties{node}.merge(found,mode);
        Properties{node}.merge(found,mode);
        return select(found,mode);
    };
    const auto items=read(all_devices);
    assert(items.size()==1 && items.front().level.percent==69);
    assert(items.front().output && items.front().logitech && items.front().name==name);
    assert(read(audio_device,false).empty() && read(logitech_devices,false).size()==1);
    present=DEVPROP_FALSE;assert(read(all_devices).empty());present=DEVPROP_TRUE;
    connected=DEVPROP_FALSE;assert(read(all_devices).empty());connected=DEVPROP_TRUE;
    level=0;assert(read(audio_device).front().level.percent==0);
    level=255;assert(read(all_devices).empty());
    life=100;assert(read(audio_device).front().level.percent==100);
    data[2].BufferSize=1;assert(read(all_devices).empty());data[2].BufferSize=sizeof(life);
    data[0].Type=DEVPROP_TYPE_STRING;assert(read(all_devices).empty());
    const auto none=scan(no_devices);
    assert(none.devices.empty() && !none.headset_offline);
    assert(logitech::model_name("MX Master 3S")==L"MX Master 3S");
    assert(logitech::model_name("")==L"Logitech");
    std::cout<<"Stillbar Windows device tests passed\n";
}
