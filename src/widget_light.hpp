#pragma once
#include "panel_layout.hpp"

namespace islands::motion {
// The light belongs to the player's free slot, never to the weather button,
// Start, or the tray. Its extra width must not expand the pointer target.
inline Bounds widget_light_span(Bounds slot,Bounds player,double inset){
    const double origin=slot.x<=inset+.1 && player.x<=inset+.1?0.:std::max(slot.x,player.x-8.);
    const double length=std::clamp(115.+player.width*.76,156.,328.);
    return {origin,std::clamp(slot.right()-origin,0.,length)};
}
inline WidgetEffect widget_light_mode(const Behavior& b,bool visible,bool has_art,bool motion_allowed){
    if(!visible || !has_art || b.profile==presentation || b.profile==gaming || !b.widget_effect)return widget_off;
    return b.widget_effect==widget_particles && motion_allowed?widget_particles:widget_glow;
}
// A deterministic sequence spreads the particles in time and space. These
// points are used to bake keyframes once, and by the small settings preview.
struct Spark {
    float phase,reach,lift,wave,diameter,brightness;
    int period_ms;
    float x(float t)const{return reach*t*(1.29f-.29f*t);}
    float y(float t)const{
        const float arc=t*(2.f-t);
        return .955f-lift*arc+wave*std::sin(6.2831853f*t);
    }
    float opacity(float t)const{
        if(t<=0 || t>=1)return 0;
        if(t<.12f)return brightness*t/.12f;
        const float fade=(1-t)/.88f;
        return brightness*fade*(.5f+.5f*fade);
    }
};
inline constexpr unsigned spark_count=23;
inline Spark spark(unsigned i){
    const auto sample=[i](unsigned seed){
        auto h=(i+seed*43u)*0x9e3779b9u;
        h=(h^(h>>16))*0x45d9f3bu;
        return static_cast<float>((h^(h>>16))&65535u)/65536.f;
    };
    const float phase=(static_cast<float>((i*9+7)%spark_count)+sample(2))/spark_count;
    return {phase,.52f+.46f*sample(5),.10f+.78f*sample(13),
        .10f*(sample(7)-.5f),3.8f+4.3f*sample(11),.68f+.32f*sample(3),
        3700+static_cast<int>(sample(17)*3100)};
}
}
