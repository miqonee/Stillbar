#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "device_query.hpp"
#include <cassert>
#include <iostream>

using namespace islands;
using namespace islands::peripherals;

template<class T> DEVPROPERTY property(DEVPROPKEY key,DEVPROPTYPE type,T& value){
    return {{key,DEVPROP_STORE_SYSTEM,nullptr},type,sizeof(value),&value};
}
int main(){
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
    assert(scan(no_devices).empty());
    assert(logitech::model_name("MX Master 3S")==L"MX Master 3S");
    assert(logitech::model_name("")==L"Logitech");
    std::cout<<"Stillbar Windows device tests passed\n";
}
