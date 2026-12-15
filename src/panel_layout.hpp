#pragma once
#include "behavior.hpp"
#include "spring.hpp"

namespace islands::motion {
struct Bounds {
    double x=0,width=0;
    double mid()const{return x+width*.5;}
    double right()const{return x+width;}
    bool contains(double at,double margin=0)const{return at>=x-margin && at<right()+margin;}
};

inline constexpr double time_width=64,mini_width=time_width,cover_width=42,controls_width=126,player_width=272;
inline constexpr double art_center=20,play_width=26,mini_toggle_x=mini_width-play_width-2;
inline constexpr double compressed_x=.34,compressed_y=.05;
inline constexpr int compressed_drop=3;
inline Number clock_period(const Behavior& b,Number animation_ms){
    return animation_ms && visual_hide(b.hide)?b.duration:animation_ms;
}
// Bridge only the gap to a visible neighbour. Auto-hide policies are independent.
inline double bridge(bool enabled,bool visible,double gap,double height){
    return enabled && visible && gap>=0 && gap<22?gap+height*.5:0.;
}
inline double shadow_strength(Number depth){
    return std::sqrt(std::min(depth,100u)/100.);
}
inline bool follows_pointer(const Behavior& b){
    return visual_hide(b.hide) || b.glint || b.magnet || minimal_clock(b);
}
inline bool needs_groups(const Behavior& b){
    return follows_pointer(b) || b.alerts || b.wheel || b.shadow || b.intro || b.center!=50 || b.left || b.right;
}
// Rebuilding the temporary transforms restores Explorer's originals. Only
// do that when the set of affected groups changes, never on every slider tick.
inline bool interaction_changed(const Behavior& before,const Behavior& after){
    return needs_groups(before)!=needs_groups(after) || before.hide!=after.hide ||
           slide_side(before,0)!=slide_side(after,0) || slide_side(before,2)!=slide_side(after,2) ||
           minimal_clock(before)!=minimal_clock(after) || before.mini!=after.mini ||
           before.devices!=after.devices || before.alerts!=after.alerts || before.wheel!=after.wheel;
}
inline Bounds clock_bounds(Bounds tray,double screen) {
    const double width=std::min({time_width,tray.width,screen});
    return {std::clamp(tray.right()-width,0.,screen-width),width};
}
// The edge wakes a hidden island. Once visible, keep the path from the edge
// to its controls usable even when the island was dragged towards the centre.
inline bool side_hover(unsigned index,double x,double width,Bounds slot,bool visible){
    if(x<0 || x>=width)return false;
    if(index==0)return x<6 || (visible && x<slot.right()+5);
    return x>=width-6 || (visible && x>=slot.x-5);
}
struct ClockPeek {
    Gate gate{false};
    bool expanded=false;
    bool update(bool hover,bool keep,bool expand,bool full,std::uint64_t now,const Behavior& b){
        const bool forced=expand || (gate.visible && keep);
        if(full)gate={false};
        else gate.update(hover || forced,forced,now,b);
        if(!gate.visible)expanded=false;
        else if(expand)expanded=true;
        return expanded;
    }
    void tap(){if(gate.visible)expanded=true;}
};
inline Bounds notice_bounds(double screen,Bounds apps,Bounds free,bool over_apps){
    if(!over_apps && free.width<156)return {};
    const auto w=std::min(screen-24,std::clamp(over_apps?apps.width:free.width,156.,360.));
    return {std::clamp(over_apps?apps.mid()-w/2:free.right()-w,0.,screen-w),w};
}
struct PanelSlots {
    Bounds left,right;
    bool use_right(bool native)const{
        return native && left.width<controls_width &&
            (right.width>=controls_width || (left.width<mini_width && right.width>=mini_width) ||
             (left.width<cover_width && right.width>=cover_width));
    }
};
// The weather button can be on either side of Start. Keep the larger
// contiguous space on that side, including clearance for the hit region.
inline Bounds free_span(double first,double last,Bounds widget){
    const auto span=[](double a,double b){return Bounds{a,std::max(0.,b-a)};};
    if(widget.width<=0 || widget.right()<=first-12 || widget.x>=last+12)return span(first,last);
    const auto before=span(first,std::min(last,widget.x-12));
    const auto after=span(std::max(first,widget.right()+12),last);
    return after.width>before.width?after:before;
}
inline PanelSlots panel_slots(double inset,Bounds apps,double tray_x,Bounds widget) {
    return {free_span(inset,apps.x-12,widget),free_span(apps.right()+12,tray_x-10,widget)};
}
inline Bounds after_player(Bounds slot,double right) {
    const auto next=std::max(slot.x,right+12);
    return {next,std::max(0.,slot.right()-next)};
}
inline Bounds battery_slot(Bounds apps,Bounds widget,double player_right,double end) {
    return free_span(std::max(apps.right(),player_right)+12,end,widget);
}
// A wide tray needs more travel time. Keep a zero period instantaneous.
inline Number tray_duration(Number period,double distance){
    return static_cast<Number>(std::lround(period*std::clamp(std::sqrt(std::max(0.,distance)/104.),1.,1.5)));
}
// The settings preview samples the same cubic curve that runs independently on
// the compositor. On a reversal, shorten the remaining trip, including at 0 ms.
struct TrayTiming {
    bool initialized=false,open=false;
    double from=0;
    std::uint64_t started=0;
    Number duration=0;
    bool moving(std::uint64_t now)const{return duration && now-started<duration;}
    double progress(std::uint64_t now)const{
        if(!moving(now))return open?1.:0.;
        const auto t=static_cast<double>(now-started)/duration;
        return std::lerp(from,open?1.:0.,t*t*(3-2*t));
    }
    bool returning(Bounds clock,double extent,double x,std::uint64_t now)const{
        if(open || !moving(now))return false;
        return x>=clock.x-extent*progress(now)-3 && x<clock.right()+6;
    }
    bool update(bool show,Number period,std::uint64_t now){
        if(initialized && open==show && (period || !duration))return false;
        from=initialized?progress(now):static_cast<double>(show);
        open=show;started=now;initialized=true;
        const double distance=std::abs(static_cast<double>(open)-from);
        duration=distance<.001?0:static_cast<Number>(std::lround(period*std::max(.3,std::sqrt(distance))));
        return true;
    }
};
// The native tray includes its own time, date and notification button.
// A shared zero key keeps the two clocks exclusive even between keyframes.
// On a reversal only fade out what is still visible. Without a clip, wait
// for the battery row to clear the native bounds before showing the tray.
struct TrayOpacity { double native,clock; };
template<class Emit>
inline void tray_fade(bool open,bool masked,Number duration,double native_alpha,TrayOpacity current,Emit emit){
    if(duration){
        // A template refresh may expose both base values before a reversal.
        if(current.native>0 && current.clock>0){
            if(open)current.native=0;
            else current.clock=0;
        }
        const double clock_share=masked?.42:.88;
        const double retiring=open?current.clock:(native_alpha>0?std::min(1.,current.native/native_alpha):0.);
        const double share=open?clock_share:1-clock_share;
        emit(0.,current);
        if(retiring>0){
            const double remaining=share*retiring;
            emit(duration*remaining/(remaining+1-share),TrayOpacity{0,0});
        }
    }
    emit(static_cast<double>(duration),open?TrayOpacity{native_alpha,0}:TrayOpacity{0,1});
}
struct DeviceTrack {
    double x=0,travel=0,limit=0;
    bool operator==(const DeviceTrack&)const=default;
};
// Leave all cells on the same side of the weather button for the entire
// transition. Lower-priority cells fade before reaching the app hit region.
inline DeviceTrack device_track(Bounds folded,double open_edge,double occupied){
    const auto x=folded.right()-occupied;
    const auto travel=std::max(0.,folded.right()-open_edge);
    const auto room=folded.width-occupied;
    return {x,travel,room>=travel?2.:room>0?room/travel:0.};
}
inline Bounds player_hitbox(Bounds player,bool native) {
    if(!native)return player;
    const auto left=std::max(0.,player.x-8);
    return {left,player.right()+8-left};
}
inline double player_target(double room,bool mini,bool expand) {
    if(mini && (!expand || room<controls_width))return room>=mini_width?mini_width:cover_width;
    return room>=player_width?player_width:controls_width;
}
// Crossing the cover on the way to Play must not move the button away.
// Once open, retain the usual hover area over all transport controls.
struct MiniHover {
    bool expanded=false;
    std::uint64_t open_at=0,close_at=0;
    bool update(std::uint64_t now,bool over_player,double offset,bool force){
        const bool cover=over_player && offset<mini_toggle_x;
        if(!cover)open_at=0;
        else if(!open_at)open_at=now+150;
        const bool want=force || (expanded?over_player:(cover && now>=open_at));
        if(want)close_at=now+130;
        if(expanded==want || (!want && now<close_at))return false;
        expanded=want;
        return true;
    }
};
struct PlayerReveal {
    double ring,controls,caption;
    bool play;
};
// Drive all layers from the same animated width. During a reversal there
// is no independent fade timer to finish in the wrong direction.
inline PlayerReveal player_reveal(double width,double room){
    const auto ramp=[width](double begin,double end){
        const auto n=std::clamp((width-begin)/(end-begin),0.,1.);
        return n*n*(3-2*n);
    };
    return {1-ramp(mini_width,94),ramp(118,room<player_width?controls_width:164),ramp(168,220),width>=mini_width};
}

// Animate only transitions into/out of the compact player. A monitor resize
// or an expanding app group must release the space immediately.
struct PlayerWidth {
    Spring spring;
    double update(double target,double room,Number period_ms,bool animate,Clock::time_point now) {
        const double period=period_ms/1000.;
        if(!spring.initialized() || !animate || !period_ms || room<target || target==cover_width || spring.target()==cover_width ||
           (spring.target()!=target && target!=mini_width && spring.target()!=mini_width)){
            spring.reset(target,target,0,period,now);
            return target;
        }
        if(spring.target()!=target)spring.retarget(target,period,now);
        return std::clamp(spring.at(now).position,mini_width,std::max(mini_width,std::min(room,player_width)));
    }
    bool pending(Clock::time_point now)const{
        if(!spring.initialized() || spring.settled(now))return false;
        const auto value=spring.at(now);
        return std::abs(value.position-spring.target())>.05 || std::abs(value.velocity)>.5;
    }
};
}
