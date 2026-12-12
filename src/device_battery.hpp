#pragma once
#include "behavior.hpp"
#include <map>

namespace islands::peripherals {
enum class Kind : Number { other, headphones, mouse, keyboard };
struct Level {
    int percent=-1;
    Kind kind=Kind::other;
    bool operator==(const Level&)const=default;
};
using Levels=std::array<Level,3>;
struct Device {
    std::wstring name;
    Level level;
    bool output=false,logitech=false,connected=true;
};
using Inventory=std::map<std::wstring,Device>;
inline bool valid(int percent){return percent>=0 && percent<=100;}
inline void classify(Device& device,std::wstring description){
    for(auto& ch:description)ch=static_cast<wchar_t>(std::towlower(ch));
    const auto has=[&](std::wstring_view text){return description.find(text)!=description.npos;};
    if(has(L"logitech") || has(L"logi ") || has(L"vid_046d") || has(L"vid&02046d") ||
       has(L"vid&0002046d") || has(L"vid&000101da") || has(L"vid&0101da"))device.logitech=true;
    if(device.output || has(L"headset") || has(L"headphone") || has(L"наушник"))device.level.kind=Kind::headphones;
    else if(device.level.kind==Kind::other){
        if(has(L"mouse") || has(L"мышь") || has(L"mx master") || has(L"mx anywhere"))device.level.kind=Kind::mouse;
        else if(has(L"keyboard") || has(L"клавиатур") || has(L"mx keys"))device.level.kind=Kind::keyboard;
    }
}
inline std::vector<Device> select(const Inventory& inventory,Number filter){
    std::vector<Device> result;
    for(const auto& [id,item]:inventory){
        if(!item.connected || !valid(item.level.percent))continue;
        if(((filter&audio_device) && item.output) || ((filter&logitech_devices) && item.logitech))
            result.push_back(item);
    }
    std::stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){
        if(a.output!=b.output)return a.output;
        return a.level.percent<b.level.percent;
    });
    if(result.size()>Levels{}.size())result.resize(Levels{}.size());
    return result;
}
inline constexpr double badge_width=62;
inline const wchar_t* glyph(Kind kind){
    switch(kind){
    case Kind::headphones:return L"\xE7F6";
    case Kind::mouse:return L"\xE962";
    case Kind::keyboard:return L"\xE765";
    default:return L"\xE772";
    }
}
inline std::size_t fit(const Levels& levels,double available){
    std::size_t count=0;
    while(count<levels.size() && valid(levels[count].percent) && available>=badge_width){
        ++count;available-=badge_width;
    }
    return count;
}
}
