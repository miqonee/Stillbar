#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <cwctype>

namespace islands {
using Number = std::uint32_t;
enum HideMode : Number { stationary, together, separate, edge };
enum Profile : Number { personal, minimal, work, music, gaming, presentation };
enum Policy : Number { pinned, automatic, contextual, side, side_clock };
enum DeviceFilter : Number { no_devices=0, audio_device=1, logitech_devices=2, all_devices=3 };
enum WidgetEffect : Number { widget_off, widget_glow, widget_particles };
enum EffectLevel : Number { effect_minimum, effect_standard, effect_maximum };
inline constexpr float glint_strength(Number level){
    return level==effect_minimum?.26f:level==effect_maximum?1.f:.56f;
}
inline constexpr double hover_scale(Number level,bool icon=true){
    if(icon)return level==effect_minimum?1.08:level==effect_maximum?1.34:1.18;
    return level==effect_minimum?1.05:level==effect_maximum?1.19:1.10;
}
enum Theme : Number { system_theme, glass, frosted, dark_glass, clear_glass, wallpaper, scheduled };
inline bool theme_dark(Number theme,bool night,bool system_dark){
    return theme==dark_glass || (theme==scheduled?night:system_dark);
}
inline double surface_opacity(double alpha,bool adapt,bool maximized){
    if(!adapt || alpha==0)return alpha;
    return maximized?std::max(alpha,.96):alpha*.74;
}
inline constexpr const wchar_t* profile_names[]{L"Мои настройки", L"Минимализм", L"Работа", L"Музыка", L"Игры", L"Презентация"};
struct Behavior {
    Number hide=stationary, player=automatic, apps=automatic, tray=automatic;
    Number delay=800, reveal=100, duration=220, motion=1;
    Number length=84, thickness=3, alpha=70, color=0, progress=1;
    Number theme=system_theme, shadow=0, magnet=0, glint=0, merge=0, intro=0, adapt=0;
    Number mini=0, announce=0, wheel=0, tint=0, spectrum=0, lyrics=0;
    Number profile=personal, alerts=0, saver=1, player_key=0, profile_key=0;
    Number left=0, center=50, right=0;
    Number clock=0, devices=no_devices, primary_only=0, widget_effect=widget_off, dock=0;
    Number magnet_level=effect_standard, glint_level=effect_standard;
    Number tray_maximized_only=0;
    bool operator==(const Behavior&) const = default;
};
// One set of limits for the editor, settings files and shared memory.
struct Field {
    const wchar_t* key;
    Number Behavior::*member;
    Number high, low=0;
};
inline constexpr Field fields[]{
    {L"Hide",&Behavior::hide,edge}, {L"Player",&Behavior::player,side}, {L"Apps",&Behavior::apps,contextual},
    {L"Tray",&Behavior::tray,side_clock}, {L"Delay",&Behavior::delay,4000}, {L"Reveal",&Behavior::reveal,600},
    {L"Duration",&Behavior::duration,600}, {L"Motion",&Behavior::motion,2}, {L"Length",&Behavior::length,200,16},
    {L"Thickness",&Behavior::thickness,8}, {L"Alpha",&Behavior::alpha,100}, {L"Color",&Behavior::color,4},
    {L"Progress",&Behavior::progress,1}, {L"Theme",&Behavior::theme,scheduled}, {L"Shadow",&Behavior::shadow,100},
    {L"Magnet",&Behavior::magnet,1}, {L"Glint",&Behavior::glint,1}, {L"Merge",&Behavior::merge,1},
    {L"Intro",&Behavior::intro,1}, {L"Adapt",&Behavior::adapt,1}, {L"Mini",&Behavior::mini,1},
    {L"Announce",&Behavior::announce,1}, {L"Wheel",&Behavior::wheel,1}, {L"Tint",&Behavior::tint,1},
    {L"Spectrum",&Behavior::spectrum,2}, {L"Lyrics",&Behavior::lyrics,1}, {L"Profile",&Behavior::profile,presentation},
    {L"Alerts",&Behavior::alerts,1}, {L"Saver",&Behavior::saver,1}, {L"PlayerKey",&Behavior::player_key,65535},
    {L"ProfileKey",&Behavior::profile_key,65535}, {L"Left",&Behavior::left,100}, {L"Center",&Behavior::center,100},
    {L"Right",&Behavior::right,100}, {L"MinimalClock",&Behavior::clock,1},
    {L"DeviceBattery",&Behavior::devices,all_devices}, {L"PrimaryOnly",&Behavior::primary_only,1},
    {L"WidgetEffect",&Behavior::widget_effect,widget_particles}, {L"WindowsBehindIslands",&Behavior::dock,1},
    {L"MagnetLevel",&Behavior::magnet_level,effect_maximum}, {L"GlintLevel",&Behavior::glint_level,effect_maximum},
    {L"TrayMaximizedOnly",&Behavior::tray_maximized_only,1}
};
inline void validate(Behavior& b) {
    for(const auto& f:fields) if(b.*f.member<f.low || b.*f.member>f.high)b.*f.member=Behavior{}.*f.member;
    if(b.tray==pinned)b.tray_maximized_only=0;
}
inline Behavior resolve(Behavior b, bool battery) {
    validate(b);
    const bool use_edge=b.hide==edge;
    switch(b.profile){
    case minimal: b.hide=together;break;
    case work: b.hide=separate;b.player=automatic;b.apps=pinned;b.tray=contextual;b.tray_maximized_only=0;break;
    case music: b.hide=separate;b.player=pinned;b.apps=automatic;b.tray=automatic;b.tray_maximized_only=0;b.tint=1;b.mini=0;break;
    case gaming: b.hide=together;b.thickness=0;b.alerts=b.announce=b.clock=b.devices=0;break;
    case presentation: b.announce=b.alerts=b.lyrics=b.tint=b.progress=b.devices=b.widget_effect=0;break;
    default:break;
    }
    if(use_edge)b.hide=edge;
    if(b.profile==gaming || (b.saver && battery))b.shadow=b.magnet=b.glint=b.intro=b.duration=0;
    return b;
}

// The original 0.8.0 "leave clock" tray policy remains authoritative when
// individual auto-hide is active. The independent setting also works on Windows' bar.
inline bool edge_clock(const Behavior& b){return b.hide==separate && b.tray==side_clock;}
// Keep the reveal gesture in Tray so switching the condition on preserves it.
inline bool conditional_tray(const Behavior& b){
    return b.hide==separate && b.tray_maximized_only && b.tray!=pinned;
}
inline bool keep_tray_visible(const Behavior& b,bool maximized,bool full){
    return conditional_tray(b) && !maximized && !full;
}
inline void select_tray(Behavior& b,Number mode,bool conditional){
    b.tray=conditional && mode==pinned?automatic:mode;
    b.tray_maximized_only=conditional;
    b.clock=b.tray==contextual || b.tray==side_clock;
}
inline bool slide_side(const Behavior& b,unsigned index){
    return b.hide==separate && ((index==0 && b.player==side) || (index==2 && (b.tray==side || b.tray==side_clock)));
}
inline bool minimal_clock(const Behavior& b) {
    return b.hide==separate?(b.tray==contextual || edge_clock(b)):b.clock!=0;
}
inline void set_minimal_clock(Behavior& b,bool enabled) {
    if(conditional_tray(b)){
        const bool right=slide_side(b,2);
        select_tray(b,enabled?(right?side_clock:contextual):(right?side:automatic),true);
        return;
    }
    b.clock=enabled;
    if(b.hide==separate && !(enabled && edge_clock(b)))b.tray=enabled?contextual:pinned;
}
inline bool visual_hide(Number hide){return hide==together || hide==separate;}

struct Gate {
    bool visible=true;
    std::uint64_t changed=0;
    bool waiting=false;
    bool update(bool want,bool immediate,std::uint64_t now,const Behavior& b) {
        if(immediate || visible==want) {waiting=false;visible=want;return visible;}
        if(!waiting){changed=now;waiting=true;}
        if(now-changed >= (want?b.reveal:b.delay)){visible=want;waiting=false;}
        return visible;
    }
};
inline bool wants_open(Number rule, bool hover, bool interaction, bool condition) {
    return interaction || hover || rule==pinned || (rule==contextual && condition);
}
// A mouse press, capture or menu can keep an island open. Only a real
// keyboard focus inside it may bypass the bottom edge while it is hidden.
struct IslandInteraction {
    bool pressed=false,menu=false,keyboard=false;
    bool hold(bool open)const{return keyboard || (open && (pressed || menu));}
};
// Mouse capture, taskbar activation and XAML popup windows are shared by
// the player and the tray. Only an interaction with the tray may wake it.
struct TrayInteraction {
    bool pressed=false,focused=false,overflow=false,menu=false,player=false;
    bool hold(bool open)const{
        return pressed || overflow || (!player && (focused || (open && menu)));
    }
};
inline Number rule_for(std::wstring_view rules, std::wstring_view exe, Number fallback){
    if(exe.empty())return fallback;
    while(!rules.empty()){
        const auto item=rules.substr(0,rules.find(L';'));
        const auto eq=item.find(L'=');
        if(eq==exe.size() && item.size()==eq+2 && item.back()>=L'0' && item.back()<=L'5' &&
            std::equal(exe.begin(),exe.end(),item.begin(),[](wchar_t a,wchar_t b){return std::towlower(a)==std::towlower(b);}))
            return static_cast<Number>(item.back()-L'0');
        if(item.size()==rules.size())break;
        rules.remove_prefix(item.size()+1);
    }
    return fallback;
}
struct Line { std::int64_t ms; std::wstring text; };
inline std::vector<Line> parse_lyrics(std::wstring_view source){
    std::vector<Line> result;
    while(!source.empty() && result.size()<4096){
        auto line=source.substr(0,source.find(L'\n'));
        source.remove_prefix(std::min(line.size()+1,source.size()));
        if(!line.empty() && line.back()==L'\r')line.remove_suffix(1);
        std::vector<Number> stamps;
        while(line.starts_with(L"[") && stamps.size()<32){
            auto end=line.find(L']');if(end==line.npos)break;
            auto stamp=line.substr(1,end-1);line.remove_prefix(end+1);
            const auto colon=stamp.find(L':');
            if(colon<1 || colon>3 || stamp.size()<colon+3 || stamp.size()>colon+7)continue;
            const auto number=[](std::wstring_view digits){
                int value=0;
                for(const auto c:digits){
                    if(c<L'0' || c>L'9')return -1;
                    value=value*10+static_cast<int>(c-L'0');
                }
                return value;
            };
            const int minutes=number(stamp.substr(0,colon)),seconds=number(stamp.substr(colon+1,2));
            if(minutes<0 || seconds<0 || seconds>=60)continue;
            int ms=0;
            if(stamp.size()>colon+3){
                if(stamp[colon+3]!=L'.' && stamp[colon+3]!=L':')continue;
                const auto fraction=stamp.substr(colon+4);
                ms=number(fraction);
                if(ms<0 || fraction.empty())continue;
                if(fraction.size()==1)ms*=100;
                if(fraction.size()==2)ms*=10;
            }
            stamps.push_back(static_cast<Number>((minutes*60+seconds)*1000+ms));
        }
        for(auto ms:stamps)result.push_back({ms,std::wstring(line.substr(0,220))});
    }
    std::stable_sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.ms<b.ms;});
    return result;
}
}
