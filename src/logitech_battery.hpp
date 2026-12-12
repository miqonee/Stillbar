#pragma once
#include "device_battery.hpp"
#include <optional>

// HID++ 2.0, long reports only. Request the device's own percentage, never
// derive one from coarse charge flags, voltage or a disconnected receiver.
namespace islands::peripherals::logitech {
using Byte=std::uint8_t;
using Report=std::array<Byte,20>;
inline constexpr Byte client=0x0c;
inline constexpr Byte receiver_slots(unsigned product){
    switch(product){
    case 0xc52b:case 0xc532:case 0xc548:return 6; // Unifying, Bolt
    case 0xc539:case 0xc53a:case 0xc53d:case 0xc53f: // LIGHTSPEED
    case 0xc541:case 0xc545:case 0xc547:case 0xc54d:return 1;
    default:return 0;
    }
}
inline bool matches(const Report& reply,const Report& request){
    return std::equal(request.begin(),request.begin()+4,reply.begin());
}
inline bool rejected(const Report& reply,const Report& request){
    return reply[0]==request[0] && reply[1]==request[1] && reply[2]==0xff &&
           reply[3]==request[2] && reply[4]==request[3];
}
struct Reading {
    int percent=-1;
    Kind kind=Kind::other;
    std::string name;
};

template<class Exchange>
Reading query(Exchange& exchange,Byte slot,Byte marker){
    bool responsive=true;
    const auto ask=[&](Byte index,Byte function,Byte a=0,Byte b=0,Byte c=0)->std::optional<Report>{
        if(!responsive)return {};
        const Report request{0x11,slot,index,static_cast<Byte>(function|client),a,b,c};
        auto reply=exchange(request);
        if(reply && matches(*reply,request))return reply;
        // All GetFeature replies share a header. After a timeout a late
        // response could be mistaken for a different feature on this slot.
        responsive=false;
        return {};
    };
    // Echoed marker disambiguates late replies from a previous scan.
    const auto ping=ask(0,0x10,0,0,marker);
    if(!ping || (*ping)[4]<2 || (*ping)[6]!=marker)return {};
    const auto feature=[&](unsigned id)->Byte{
        const auto reply=ask(0,0,static_cast<Byte>(id>>8),static_cast<Byte>(id));
        return reply && (*reply)[4]<0x80?(*reply)[4]:0;
    };
    Reading result;
    if(const auto unified=feature(0x1004)){
        const auto caps=ask(unified,0);
        if(caps && ((*caps)[5]&2)){
            const auto state=ask(unified,0x10);
            if(state && valid((*state)[4]))result.percent=(*state)[4];
        }
    }
    if(!valid(result.percent)){
        const auto battery=feature(0x1000);
        if(!battery)return {};
        const auto caps=ask(battery,0x10);
        if(!caps || (*caps)[4]<10 || !((*caps)[5]&2))return {};
        const auto state=ask(battery,0);
        // Zero on BatteryLevelStatus denotes unknown, unlike UnifiedBattery.
        if(!state || !(*state)[4] || !valid((*state)[4]))return {};
        result.percent=(*state)[4];
    }
    if(const auto model=feature(0x0005)){
        if(const auto type=ask(model,0x20)){
            switch((*type)[4]){
            case 0:case 2:result.kind=Kind::keyboard;break;
            case 3:case 5:result.kind=Kind::mouse;break;
            }
        }
        const auto length=ask(model,0);
        if(length && (*length)[4]<=64){
            const auto size=(*length)[4];
            while(result.name.size()<size){
                const auto chunk=ask(model,0x10,static_cast<Byte>(result.name.size()));
                if(!chunk){result.name.clear();break;}
                const auto count=std::min<std::size_t>(16,size-result.name.size());
                result.name.append(reinterpret_cast<const char*>(chunk->data()+4),count);
            }
        }
    }
    return result;
}
}
