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

inline constexpr double time_width=64,mini_width=42,controls_width=126,player_width=272;
inline Number clock_period(const Behavior& b,Number animation_ms){
    return animation_ms && visual_hide(b.hide)?b.duration:animation_ms;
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
           minimal_clock(before)!=minimal_clock(after) || before.mini!=after.mini ||
           before.devices!=after.devices || before.alerts!=after.alerts || before.wheel!=after.wheel;
}
inline Bounds clock_bounds(Bounds tray,double screen) {
    const double width=std::min({time_width,tray.width,screen});
    return {std::clamp(tray.right()-width,0.,screen-width),width};
}
struct PanelSlots {
    Bounds left,right;
    bool use_right(bool native)const{
        return native && left.width<controls_width &&
            (right.width>=controls_width || (left.width<mini_width && right.width>=mini_width));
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
inline Bounds player_hitbox(Bounds player,bool native) {
    if(!native)return player;
    const auto left=std::max(0.,player.x-8);
    return {left,player.right()+8-left};
}
inline double player_target(double room,bool mini,bool expand) {
    if(mini && (!expand || room<controls_width))return mini_width;
    return room>=player_width?player_width:controls_width;
}
struct PlayerReveal {
    double ring,controls,caption;
};
// Drive all layers from the same animated width. During a reversal there
// is no independent fade timer to finish in the wrong direction.
inline PlayerReveal player_reveal(double width,double room){
    const auto ramp=[width](double begin,double end){
        const auto n=std::clamp((width-begin)/(end-begin),0.,1.);
        return n*n*(3-2*n);
    };
    return {1-ramp(mini_width,94),ramp(118,room<player_width?controls_width:164),ramp(168,220)};
}

// Animate only transitions into/out of the compact player. A monitor resize
// or an expanding app group must release the space immediately.
struct PlayerWidth {
    Spring spring;
    double update(double target,double room,Number period_ms,bool animate,Clock::time_point now) {
        const double period=period_ms/1000.;
        if(!spring.initialized() || !animate || !period_ms || room<target ||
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
