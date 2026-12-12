#pragma once
#include "media_lifecycle.hpp"
#include <optional>

namespace islands {
// GSMTC can succeed with a null playback object while a session is being replaced.
template<class Info> std::optional<PlaybackState> playback_state(const Info& info) {
    if(!info)return std::nullopt;
    return static_cast<PlaybackState>(info.PlaybackStatus());
}
enum class MediaReadFailure {missing,exception};
enum class PlaybackCommand {none,play,pause,toggle};

// Some GSMTC providers implement individual controls but reject Toggle.
// Use the same decision for button availability and for the actual request.
template<class Controls> PlaybackCommand playback_command(const Controls& controls,bool playing) {
    if(!controls)return PlaybackCommand::none;
    try{
        if(playing && controls.IsPauseEnabled())return PlaybackCommand::pause;
        if(!playing && controls.IsPlayEnabled())return PlaybackCommand::play;
    }catch(...){
        if(controls.IsPlayPauseToggleEnabled())return PlaybackCommand::toggle;
        throw;
    }
    return controls.IsPlayPauseToggleEnabled()?PlaybackCommand::toggle:PlaybackCommand::none;
}
struct PlaybackOptions {
    bool previous=false,next=false,toggle=false,can_seek=false;
    double rate=1.;
};
template<class Info,class Failed> PlaybackOptions playback_options(const Info& info,bool playing,Failed failed) {
    PlaybackOptions value;
    try{
        if(const auto controls=info.Controls()){
            // A missing capability must not disable unrelated transport buttons.
            const auto read=[&](auto property){
                try{return property();}
                catch(...){failed(MediaReadFailure::exception);return false;}
            };
            value.previous=read([&]{return controls.IsPreviousEnabled();});
            value.next=read([&]{return controls.IsNextEnabled();});
            value.toggle=read([&]{return playback_command(controls,playing)!=PlaybackCommand::none;});
            value.can_seek=read([&]{return controls.IsPlaybackPositionEnabled();});
        }else failed(MediaReadFailure::missing);
    }catch(...){failed(MediaReadFailure::exception);}
    try{const auto rate=info.PlaybackRate();if(rate && std::isfinite(rate.Value()) && rate.Value()>0)value.rate=rate.Value();}
    catch(...){failed(MediaReadFailure::exception);}
    return value;
}
}
