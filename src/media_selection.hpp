#pragma once
#include <algorithm>
#include <cstdint>
#include <span>

namespace islands {
struct MediaCandidate {std::uint64_t id=0;bool playing=false,resumable=true,preferred=false;};
struct MediaSelection {std::uint64_t active=0,requested=0;};
inline MediaSelection choose_media_source(std::span<const MediaCandidate> sources,std::uint64_t requested,std::uint64_t current,std::uint64_t previous) {
    const MediaCandidate *manual=nullptr,*system=nullptr,*retained=nullptr,*playing=nullptr,*preferred=nullptr,*paused=nullptr;
    for(const auto& source:sources){
        if(source.id==requested)manual=&source;
        if(source.id==current)system=&source;
        if(source.id==previous)retained=&source;
        if(source.playing && !playing)playing=&source;
        if(source.playing && source.preferred && !preferred)preferred=&source;
        if(source.resumable && !paused)paused=&source;
    }
    if(requested && manual && (manual->playing || manual->resumable || !playing))return {manual->id,requested};
    // Multiple browser tabs can share an app ID. Prefer the system's tab,
    // then the current tab, before considering enumeration order.
    if(preferred){
        if(system && system->playing && system->preferred)return {system->id,0};
        if(retained && retained->playing && retained->preferred)return {retained->id,0};
        return {preferred->id,0};
    }
    if(system && system->playing)return {system->id,0};
    if(retained && retained->playing)return {retained->id,0};
    if(playing)return {playing->id,0};
    if(retained && retained->resumable)return {retained->id,0};
    if(system && system->resumable)return {system->id,0};
    if(paused)return {paused->id,0};
    if(retained)return {retained->id,0};
    if(system)return {system->id,0};
    return {sources.empty()?0:sources.front().id,0};
}
}
