#include "behavior.hpp"
#include "media_selection.hpp"
#include "media_timeline.hpp"
#include "media_observation.hpp"
#include "panel_layout.hpp"
#include "widget_light.hpp"
#include "device_battery.hpp"
#include "logitech_battery.hpp"
#include <cassert>
#include <iostream>
#include <set>
#include <limits>

using namespace islands;

static void widget_light(){
    using namespace islands::motion;
    Behavior b;
    b.tint=1;
    assert(widget_light_mode(b,true,true,true)==widget_off);
    b.tint=0;b.widget_effect=widget_particles;
    assert(widget_light_mode(b,true,true,true)==widget_particles);
    assert(widget_light_mode(b,true,true,false)==widget_glow);
    assert(widget_light_mode(b,true,false,true)==widget_off);
    assert(widget_light_mode(b,false,true,true)==widget_off);
    b.profile=presentation;
    assert(resolve(b,false).widget_effect==widget_off);
    b.profile=gaming;
    assert(widget_light_mode(b,true,true,true)==widget_off);
    const Bounds mini{4,mini_width};
    const auto folded=widget_light_span({4,340},mini,4);
    assert(folded.x==0 && folded.right()>mini.right() && folded.right()<210);
    const auto full=widget_light_span({4,340},{4,player_width},4);
    assert(full.x==0 && full.right()>player_width && full.right()<=344);
    const auto crowded=widget_light_span({156,72},{156,mini_width},4);
    assert(crowded.x>=156 && crowded.right()<=228);
    for(unsigned i=0;i<spark_count;++i){
        const auto p=spark(i);
        assert(p.phase>=0 && p.phase<1 && p.opacity(0)==0 && p.opacity(1)==0);
        assert(p.opacity(.12f)>p.opacity(.4f) && p.opacity(.4f)>p.opacity(.8f));
        for(int j=0;j<=100;++j){
            const auto t=j*.01f;
            assert(p.x(t)>=0 && p.x(t)<=1 && p.y(t)>=0 && p.y(t)<=1);
            assert(p.opacity(t)>=0 && p.opacity(t)<=1);
        }
    }
}
static void controls(){
    widget_light();
    Behavior b;
    assert(b.hide==stationary && b.profile==personal);
    std::set<std::wstring> names;
    for(const auto& field:fields){
        assert(names.insert(field.key).second);
        assert(b.*field.member>=field.low && b.*field.member<=field.high);
        auto invalid=b;
        invalid.*field.member=std::numeric_limits<Number>::max();validate(invalid);
        assert(invalid==b);
        auto top=b;top.*field.member=field.high;validate(top);assert(top.*field.member==field.high);
    }
}
static void visibility(){
    Behavior b;
    Gate g;
    assert(g.update(false,false,0,b));
    assert(g.update(false,false,799,b));
    assert(g.update(true,false,799,b));
    assert(g.update(false,false,800,b));
    assert(!g.update(false,false,1600,b));
    assert(!g.update(true,false,1700,b));
    assert(!g.update(true,false,1799,b));
    assert(g.update(true,false,1800,b));
    assert(!g.update(false,true,1800,b));
    assert(g.update(true,true,1800,b));
    b.delay=b.reveal=0;assert(!g.update(false,false,1801,b));assert(g.update(true,false,1801,b));
    assert(wants_open(pinned,false,false,false));
    assert(wants_open(automatic,false,true,false));
    assert(wants_open(automatic,true,false,false));
    assert(!wants_open(automatic,false,false,true));
    assert(!wants_open(contextual,false,false,false));
    assert(wants_open(contextual,false,false,true));
    std::array<Gate,3> separate_gates;
    separate_gates[1].update(false,true,20,b);
    assert(separate_gates[0].visible && !separate_gates[1].visible && separate_gates[2].visible);
    // Clicking the previous icon location must not bypass the reveal delay.
    for(auto policy:{automatic,contextual}){
        auto apps=separate_gates[1];
        b.reveal=50;
        IslandInteraction pointer{true,true,false};
        const auto step=[&](bool edge_hover,std::uint64_t now){
            const auto hold=pointer.hold(apps.visible);
            return apps.update(wants_open(policy,edge_hover,hold,false),hold,now,b);
        };
        assert(!step(false,100) && !step(false,500));
        pointer.pressed=false;
        assert(!step(false,600));
        pointer.menu=false;
        assert(!step(true,700) && !step(true,749) && step(true,750));
        pointer.pressed=true;
        assert(step(false,900));
        pointer.pressed=false;
        assert(!step(false,950));
        pointer.keyboard=true;
        assert(step(false,960));
    }
    // A mouse press may capture the taskbar before the player popup opens.
    TrayInteraction input;
    input.menu=true;
    assert(!input.hold(false) && input.hold(true));
    input.player=true;
    assert(!input.hold(false) && !input.hold(true));
    input.focused=true;
    assert(!input.hold(false));
    input.pressed=true;
    assert(input.hold(false));
    input={};input.focused=true;
    assert(input.hold(false));
    input={};input.overflow=true;
    assert(input.hold(true));
    input={};assert(!input.hold(true) && !input.hold(false));
}
static void scenarios(){
    Behavior b;b.announce=b.lyrics=b.alerts=b.magnet=1;
    b.profile=minimal;assert(resolve(b,false).hide==together);
    b.profile=work;auto desk=resolve(b,false);
    assert(desk.hide==separate && desk.player==automatic && desk.apps==pinned && desk.tray==contextual);
    b.profile=music;auto music_mode=resolve(b,false);assert(music_mode.player==pinned && music_mode.tint);
    b.profile=gaming;auto game=resolve(b,false);assert(game.hide==together && !game.thickness && !game.duration && !game.alerts);
    b.profile=presentation;auto talk=resolve(b,false);assert(!talk.lyrics && !talk.announce && !talk.alerts && !talk.progress);
    b.hide=edge;
    for(Number i=0;i<=presentation;++i){b.profile=i;assert(resolve(b,false).hide==edge);}
    assert(!resolve(b,true).magnet && resolve(b,false).magnet);
    b.glint=1;b.magnet_level=effect_minimum;b.glint_level=effect_maximum;
    const auto saver=resolve(b,true);
    assert(!saver.magnet && !saver.glint && saver.magnet_level==effect_minimum && saver.glint_level==effect_maximum);
    assert(rule_for(L"code.exe=2;game.exe=4",L"CODE.EXE",minimal)==work);
    assert(rule_for(L"code.exe=2;game.exe=4",L"game.exe",minimal)==gaming);
    assert(rule_for(L"code.exe=8;bad;game.exe=4",L"code.exe",minimal)==minimal);
    assert(rule_for(L"othercode.exe=2",L"code.exe",work)==work);
}
static void compact_layout(){
    Behavior b;
    assert(!minimal_clock(b) && !b.devices);
    set_minimal_clock(b,true);assert(minimal_clock(b) && b.hide==stationary);
    b.hide=separate;
    assert(!minimal_clock(b));
    b.clock=0;b.tray=contextual;assert(minimal_clock(b));
    set_minimal_clock(b,false);assert(!minimal_clock(b) && b.tray==pinned);
    set_minimal_clock(b,true);assert(minimal_clock(b) && b.tray==contextual);
    b.devices=all_devices;b.profile=presentation;assert(!resolve(b,false).devices);
    b.profile=gaming;assert(!minimal_clock(resolve(b,false)));
    using namespace motion;
    Behavior plain;
    for(bool dark:{false,true}){
        assert(theme_dark(system_theme,!dark,dark)==dark);
        assert(theme_dark(dark_glass,false,dark));
        assert(theme_dark(scheduled,true,dark) && !theme_dark(scheduled,false,dark));
    }
    assert(surface_opacity(.45,false,true)==.45 && surface_opacity(0,true,true)==0);
    assert(surface_opacity(.45,true,true)>.90 && surface_opacity(.45,true,false)<.45);
    assert(bridge(true,true,12,40)==32 && bridge(true,true,22,40)==0);
    assert(!bridge(true,false,12,40) && !bridge(false,true,12,40) && !bridge(true,true,-1,40));
    assert(!shadow_strength(0) && shadow_strength(15)>.3 && shadow_strength(15)<shadow_strength(100));
    assert(glint_strength(effect_minimum)>0 && glint_strength(effect_minimum)<glint_strength(effect_standard));
    assert(glint_strength(effect_standard)<glint_strength(effect_maximum) && glint_strength(effect_maximum)==1.f);
    for(bool icon:{false,true}){
        assert(hover_scale(effect_minimum,icon)>1 && hover_scale(effect_minimum,icon)<hover_scale(effect_standard,icon));
        assert(hover_scale(effect_standard,icon)<hover_scale(effect_maximum,icon));
        assert(hover_scale(effect_maximum,icon)==(icon?1.34:1.19));
    }
    assert(clock_period(plain,140)==140 && clock_period(plain,0)==0);
    auto group=plain;group.hide=together;group.duration=345;
    assert(clock_period(group,140)==345 && clock_period(group,0)==0);
    assert(interaction_changed(plain,group));
    auto style=group;style.duration=123;style.left=25;style.shadow=55;style.glint=1;
    style.glint_level=effect_maximum;style.magnet_level=effect_minimum;
    assert(!interaction_changed(group,style));
    style.clock=1;assert(interaction_changed(group,style));
    const auto tray=clock_bounds({950,246},1200);
    assert(tray.width==64 && tray.right()==1196 && tray.contains(1199,6) && !tray.contains(1000));
    assert(clock_bounds({990,90},1024).right()==1024);
    Behavior edges;edges.hide=separate;edges.player=side;edges.tray=side_clock;
    edges.reveal=50;edges.delay=280;
    assert(minimal_clock(edges) && edge_clock(edges) && slide_side(edges,0) && slide_side(edges,2) && !slide_side(edges,1));
    assert(!side_hover(0,44,1200,{4,64},false) && side_hover(0,2,1200,{4,64},false));
    assert(!side_hover(2,1150,1200,tray,false) && side_hover(2,1199,1200,tray,false));
    assert(side_hover(2,1150,1200,tray,true) && !side_hover(2,1200,1200,tray,true));
    ClockPeek peek;peek.tap();assert(!peek.expanded);
    assert(!peek.update(true,false,false,false,10,edges) && !peek.gate.visible);
    assert(!peek.update(true,false,false,false,60,edges) && peek.gate.visible);
    assert(!peek.update(true,false,false,false,900,edges));
    peek.tap();assert(peek.update(true,false,false,false,950,edges));
    assert(peek.update(false,false,false,false,1000,edges) && peek.update(false,false,false,false,1279,edges));
    assert(!peek.update(false,false,false,false,1280,edges) && !peek.gate.visible);
    assert(peek.update(false,false,true,false,1300,edges));
    assert(!peek.update(false,false,false,true,1400,edges) && !peek.gate.visible);
    auto plain_tray=edges;plain_tray.tray=side;
    assert(!minimal_clock(plain_tray) && interaction_changed(edges,plain_tray));
    for(auto mode:{automatic,contextual,side,side_clock}){
        auto policy=edges;
        select_tray(policy,mode,true);
        assert(conditional_tray(policy) && policy.tray==mode && keep_tray_visible(policy,false,false));
        assert(!keep_tray_visible(policy,true,false) && !keep_tray_visible(policy,false,true));
        assert(slide_side(policy,2)==(mode==side || mode==side_clock));
        assert(minimal_clock(policy)==(mode==contextual || mode==side_clock));
        policy.hide=together;assert(!conditional_tray(policy));policy.hide=separate;
        policy.profile=music;assert(!conditional_tray(resolve(policy,false)));
        policy.profile=work;assert(!conditional_tray(resolve(policy,false)));
        select_tray(policy,mode,false);assert(!keep_tray_visible(policy,false,false) && policy.tray==mode);
    }
    select_tray(edges,side_clock,true);
    ClockPeek conditional;
    const auto step=[&](bool maximized,bool hover,std::uint64_t now){
        return conditional.update(hover,false,keep_tray_visible(edges,maximized,false),false,now,edges);
    };
    assert(step(false,false,0)); // Full tray while the window is restored.
    assert(step(true,false,10) && !step(true,false,290));
    assert(!step(true,true,300) && !step(true,true,350) && conditional.gate.visible);
    conditional.tap();assert(step(true,true,360));
    assert(step(true,false,400) && !step(true,false,680));
    assert(step(false,false,690));
    select_tray(edges,pinned,true);assert(edges.tray==automatic && conditional_tray(edges));
    // A layout change needs no free slot to the left of the apps.
    const Bounds apps{566,548},free{76,470};
    assert(notice_bounds(1706,apps,{},true).mid()==apps.mid());
    assert(notice_bounds(1706,apps,free,true).width==360);
    assert(notice_bounds(1706,apps,free,false).right()==free.right());
    assert(!notice_bounds(1706,apps,{0,155},false).width);
    assert(notice_bounds(960,{-8,112},{},true).x==0);
    assert(notice_bounds(960,{925,36},{},true).right()==960);
    assert(mini_width==time_width);
    assert(player_target(41,true,false)>41 && player_target(42,true,false)==cover_width);
    assert(player_target(63,true,true)==cover_width && !player_reveal(cover_width,63).play);
    assert(player_target(64,true,true)==mini_width);
    assert(player_target(126,true,true)==controls_width);
    assert(player_target(290,true,false)==mini_width);
    assert(player_target(290,true,true)==player_width);
    const auto closed=player_reveal(mini_width,300),narrow=player_reveal(controls_width,165),open=player_reveal(player_width,350);
    assert(closed.ring==1 && closed.play && !closed.controls && !closed.caption);
    assert(narrow.play && narrow.controls==1 && !narrow.ring && !narrow.caption);
    assert(open.play && open.controls==1 && open.caption==1 && !open.ring);
    MiniHover hover;
    assert(!hover.update(100,true,art_center,false));
    assert(!hover.update(190,true,mini_toggle_x,false));
    assert(!hover.update(800,true,mini_toggle_x+12,false) && !hover.expanded);
    assert(!hover.update(900,true,art_center,false));
    assert(hover.update(1050,true,art_center,false) && hover.expanded);
    assert(!hover.update(1100,true,195,false) && hover.expanded);
    assert(!hover.update(1229,false,300,false));
    assert(hover.update(1230,false,300,false) && !hover.expanded);
    assert(hover.update(1231,false,300,true) && hover.expanded);
    for(double w=42;w<=272;w+=.25){
        const auto a=player_reveal(w,300),b2=player_reveal(w+.25,300);
        assert(a.controls<=b2.controls && a.ring>=b2.ring && a.caption<=b2.caption);
        assert(a.controls>=a.caption && a.controls+a.ring<=1.);
    }
    using namespace std::chrono_literals;
    const auto start=Clock::time_point{};
    PlayerWidth width;
    assert(width.update(cover_width,56,180,true,start)==cover_width);
    assert(width.update(mini_width,300,180,true,start)==mini_width);
    assert(std::abs(width.update(272,300,180,true,start)-mini_width)<.01);
    const auto opening=width.update(272,300,180,true,start+40ms);
    assert(opening>mini_width && opening<272 && width.pending(start+40ms));
    assert(std::abs(width.update(mini_width,300,180,true,start+40ms)-opening)<.01);
    assert(width.update(mini_width,300,180,true,start+1s)==mini_width && !width.pending(start+1s));
    assert(width.update(272,300,0,false,start+1s)==272);
    assert(width.update(126,126,180,true,start+1s)==126);
    assert(width.update(cover_width,55,180,true,start+1s)==cover_width && !width.pending(start+1s));
    for(const auto ms:{0u,80u,180u,400u})for(const auto hz:{30,60,90,120,144,240}){
        PlayerWidth current;
        for(int frame=0;frame<hz*2;++frame){
            const auto now=start+std::chrono::microseconds(1'000'000LL*frame/hz);
            const auto room=frame<hz?300.:162.;
            const bool expand=frame>=hz || (frame%8)<4;
            const auto target=player_target(room,true,expand);
            const auto value=current.update(target,room,ms,true,now);
            assert(std::isfinite(value) && value>=mini_width && value<=room);
            if(!ms)assert(value==target);
        }
        assert(current.update(126,162,ms,true,start+2s)==126);
        assert(!current.pending(start+2s));
    }
}
static void compact_clock_fade(){
    using namespace motion;
    // The last 64 DIP of Explorer contain native text and the bell. The
    // headphone badge moves up to the compact clock when the tray closes.
    peripherals::Levels levels{};
    levels[0]={31,peripherals::Kind::headphones};
    const Bounds tray{1060,256},apps{420,500};
    const auto clock=clock_bounds(tray,1320);
    const auto slot=battery_slot(apps,{},0,clock.x-3);
    const auto badge=device_track(slot,tray.x-10,peripherals::badge_width);
    assert(peripherals::fit(levels,slot.width)==1 && badge.x+peripherals::badge_width<clock.x);
    for(bool masked:{false,true})for(double base:{.65,1.}){
        const auto check=[&](bool open,Number duration,TrayOpacity current){
            double last=-1;
            TrayOpacity prior{};
            tray_fade(open,masked,duration,base,current,[&](double ms,TrayOpacity frame){
                assert(ms>last && ms<=duration);
                assert(frame.clock>=0 && frame.clock<=1 && frame.native>=0 && frame.native<=base);
                assert(!frame.native || !frame.clock);
                // Each linear segment must keep one layer at zero throughout.
                assert((!prior.native && !frame.native) || (!prior.clock && !frame.clock));
                if(duration && last<0 && !(current.native && current.clock)){
                    assert(ms==0 && frame.clock==current.clock && frame.native==current.native);
                }
                last=ms;prior=frame;
            });
            assert(last==duration && prior.native==(open?base:0.) && prior.clock==(open?0.:1.));
        };
        for(bool open:{false,true}){
            check(open,0,{base,1}); // initial layout, reduced motion and full-screen changes
            check(open,180,{base,1}); // Explorer rebuilt the tray mid-transition
            for(int i=0;i<=100;++i){
                // Reverse at every opacity on either side of the handoff.
                check(open,180,{0,i/100.});
                check(open,180,{base*(i/100.),0});
            }
        }
    }
}
static void occupied_taskbar(){
    using namespace motion;
    const Bounds weather{0,156};
    const auto centered=panel_slots(4,{600,480},1420,weather);
    assert(centered.left.x>=weather.right()+12 && centered.left.width>=player_width);
    assert(!centered.use_right(true));
    const auto aligned=panel_slots(4,{0,820},1200,{});
    assert(!aligned.left.width && aligned.use_right(true) && !aligned.use_right(false));
    assert(aligned.right.x>=832 && aligned.right.right()<=1190);
    for(const auto origin:{0.,4.,centered.left.x,aligned.right.x})for(bool native:{true,false}){
        const auto bounds=player_hitbox({origin,mini_width},native);
        const auto ring=origin-bounds.x+art_center-17;
        assert(ring>=0 && ring+34<=bounds.width);
        assert(bounds.x+ring+17==origin+art_center);
        assert(art_center+14<mini_toggle_x && mini_toggle_x+play_width<=mini_width);
        assert(bounds.x>=0 && bounds.width>=mini_width && bounds.width<=mini_width+16);
    }
    const auto batteries=after_player(aligned.right,aligned.right.x+player_width);
    assert(batteries.x>aligned.right.x+player_width && batteries.right()==aligned.right.right());
    // Native taskbar at 150% scaling with a 425 px notification area.
    const Bounds apps{700,300},tray{1419+1./3,283+1./3};
    const auto clock=clock_bounds(tray,2560./1.5);
    const auto folded=battery_slot(apps,{},0,clock.x);
    const auto open=battery_slot(apps,{},0,tray.x-10);
    assert(folded.right()==clock.x && folded.right()-open.right()>220);
    assert(open.right()<=tray.x-10 && folded.x>=apps.right()+12);
    const auto player_end=aligned.right.x+player_width;
    assert(battery_slot({0,820},{},player_end,1250).x>=player_end+12);
    assert(!battery_slot({0,820},{},player_end,player_end+8).width);
    const auto blocked=battery_slot({0,820},{900,200},0,1230);
    assert(blocked.x>=1112 && blocked.right()==1230);
    const auto cell=device_track(folded,open.right(),peripherals::badge_width);
    assert(cell.limit>1 && cell.x+peripherals::badge_width==clock.x);
    assert(std::abs(cell.x-cell.travel+peripherals::badge_width-open.right())<.001);
    for(int frame=0;frame<=240;++frame){
        const double p=frame/240.;
        const double edge=std::lerp(clock.x,tray.x,p);
        assert(cell.x-cell.travel*p+peripherals::badge_width<=edge+.01);
        assert(cell.x-cell.travel*p>=apps.right()+12);
    }
    const auto clipped=device_track({880,220},960,124);
    assert(clipped.limit>0 && clipped.limit<1);
    assert(std::abs(clipped.x-clipped.travel*clipped.limit-880)<.001);
    assert(device_track({800,62},862,62).limit>1);
    assert(device_track({800,62},816,62).limit==0);
    assert(tray_duration(0,280)==0 && tray_duration(180,0)==180 && tray_duration(180,450)==270);
    const auto period=tray_duration(180,tray.width-clock.width);
    TrayTiming motion;
    assert(motion.update(false,period,1000) && !motion.moving(1000));
    assert(motion.update(true,period,1010) && motion.progress(1010)==0);
    for(unsigned t=1011;t<=1010+period;++t){
        assert(motion.progress(t)>motion.progress(t-1) && motion.progress(t)<=1);
        assert(!motion.update(true,period,t));
    }
    assert(motion.progress(1010+period)==1);
    assert(motion.update(false,period,1400));
    const auto halfway=motion.progress(1400+period/2);
    assert(halfway>.49 && halfway<.51);
    assert(motion.returning(clock,220,clock.x-80,1400+period/2));
    assert(!motion.returning(clock,220,clock.x-150,1400+period/2));
    assert(!motion.returning(clock,220,clock.x-10,1400+period));
    assert(motion.update(true,period,1400+period/2) && motion.progress(1400+period/2)==halfway);
    assert(motion.duration<period && motion.progress(1800)==1);
    assert(motion.update(false,period,1810) && motion.moving(1830));
    assert(motion.update(false,0,1830) && !motion.moving(1830) && motion.progress(1830)==0);
    assert(motion.update(true,0,1840) && motion.progress(1840)==1);
    const auto tight=panel_slots(8,{96,500},652,{});
    assert(tight.left.width>=mini_width && tight.left.width<controls_width && !tight.use_right(true));
    assert((PanelSlots{{4,50},{700,70}}.use_right(true)));
    assert((PanelSlots{{4,30},{700,45}}.use_right(true)));
    assert((!PanelSlots{{4,50},{700,55}}.use_right(true)));
    for(double start=-10;start<=920;start+=10)for(double x=0;x<1200;x+=13){
        const Bounds widget{x,100};
        const auto gaps=panel_slots(4,{start,280},1200,widget);
        for(const auto slot:{gaps.left,gaps.right}){
            assert(slot.width>=0);
            if(slot.width<cover_width)continue;
            assert(slot.x>=4 && slot.right()<=1190);
            assert(slot.right()+12<=widget.x || slot.x>=widget.right()+12);
            assert(slot.right()+12<=start || slot.x>=start+280+12);
        }
    }
}
static void device_levels(){
    using namespace peripherals;
    Inventory devices;
    assert(select(devices,all_devices).empty());
    auto& output=devices[L"A"];
    output.output=true;output.level.percent=82;classify(output,L"Logitech headset");
    auto& mouse=devices[L"B"];
    mouse.level.percent=0;classify(mouse,L"HID\\VID_046D&PID_AAAA MX Master 3S");
    auto& keyboard=devices[L"C"];
    keyboard.level.percent=100;classify(keyboard,L"Logi MX Keys");
    auto& disconnected=devices[L"D"];
    disconnected.connected=false;disconnected.logitech=true;disconnected.level.percent=1;
    auto& unknown=devices[L"E"];unknown.logitech=true;unknown.level.percent=255;
    auto& unrelated=devices[L"F"];unrelated.level.percent=33;
    assert(select(devices,no_devices).empty());
    assert(select(devices,audio_device).size()==1);
    const auto both=select(devices,all_devices);
    assert(both.size()==3 && both.front().level.kind==Kind::headphones);
    assert(both[1].level.kind==Kind::mouse && both[1].level.percent==0);
    assert(both[2].level.kind==Kind::keyboard && both[2].level.percent==100);
    output.logitech=false;
    assert(select(devices,logitech_devices).size()==2);
    Levels levels{};assert(fit(levels,500)==0);
    levels[0]=output.level;levels[1]=mouse.level;
    assert(fit(levels,-1)==0 && fit(levels,badge_width)==1 && fit(levels,500)==2);
    Device logi,other;
    classify(logi,L"VID&000101DA");
    classify(other,L"VID&000100DA");
    assert(logi.logitech && !other.logitech);
}
static void battery_reports(){
    using namespace peripherals::logitech;
    // Two consecutive 64-byte replies observed on a PRO X 2 receiver.
    const pro_x2::Frame ack{0x51,3,0,3,0x1a};
    pro_x2::Frame off{0x51,5,0,0xff,3,0x1a,11};
    assert(pro_x2::offline(off) && pro_x2::percent(off)==-1);
    off[6]=1;assert(!pro_x2::offline(off) && !pro_x2::offline(ack));
    pro_x2::Frame state{0x51,11,0,3,0x10,0,6,0,4,10,56,56,0};
    assert(pro_x2::percent(ack)==-1 && pro_x2::percent(pro_x2::battery_request)==-1);
    assert(pro_x2::percent(state)==56);
    state[12]=2;state[10]=100;assert(pro_x2::percent(state)==100);
    state[10]=255;assert(pro_x2::percent(state)==-1);
    state[10]=0;assert(pro_x2::percent(state)==0);
    state[9]=11;assert(pro_x2::percent(state)==-1);
    state[9]=10;state[1]=5;assert(pro_x2::percent(state)==-1);
    assert(receiver_slots(0xc548)==6 && receiver_slots(0xc539)==1 && !receiver_slots(0xffff));
    bool unified=true,precise=true;
    Byte charge=81;
    const std::string name="MX Keys for Business";
    const auto device=[&](Report message)->std::optional<Report>{
        assert(message[0]==0x11 && message[1]==3 && (message[3]&15)==client);
        const int function=message[3]>>4;
        switch(message[2]){
        case 0:
            if(function==1)message[4]=2;
            else{
                assert(!function);
                const int code=(message[4]<<8)|message[5];
                assert(code==0x1004 || code==0x1000 || code==5);
                message[4]=code==5?9:code==0x1000?4:unified?3:0;
            }
            break;
        case 3:case 4:
            assert(function<=1);
            if((message[2]==3)==(function==0)){message[4]=100;message[5]=precise?2:1;}
            else message[4]=charge;
            break;
        case 9:
            if(function==2)message[4]=0;
            else if(function==0)message[4]=static_cast<Byte>(name.size());
            else{
                const auto part=name.substr(message[4],16);
                std::copy(part.begin(),part.end(),message.begin()+4);
            }
            break;
        default:assert(false);
        }
        return message;
    };
    const auto keyboard=query(device,3,0x52);
    assert(keyboard.percent==81 && keyboard.name==name && keyboard.kind==peripherals::Kind::keyboard);
    unsigned calls=0;
    const auto slow=[&](Report message)->std::optional<Report>{
        if(++calls==2)return {}; // Timeout on the first GetFeature.
        return device(message);
    };
    assert(query(slow,3,0x52).percent==-1 && calls==2);
    calls=0;
    const auto optional_name=[&](Report message)->std::optional<Report>{
        if(++calls==5)return {};
        return device(message);
    };
    assert(query(optional_name,3,0x52).percent==81 && calls==5);
    charge=0;assert(query(device,3,1).percent==0);
    unified=false;assert(query(device,3,1).percent==-1);
    charge=78;assert(query(device,3,1).percent==78);
    charge=255;assert(query(device,3,1).percent==-1);
    charge=78;precise=false;assert(query(device,3,1).percent==-1);
    unified=true;assert(query(device,3,1).percent==-1);
    const auto wrong_slot=[](Report message){message[1]=4;return std::optional{message};};
    assert(query(wrong_slot,3,1).percent==-1);
    Report sent{0x11,3,9,0x1c},error{0x11,3,0xff,9,0x1c};
    assert(rejected(error,sent) && !matches(error,sent));
    error[1]=4;assert(!rejected(error,sent));
}
static void browser_playback(){
    struct Controls {
        bool play,pause,toggle;
        explicit operator bool()const{return true;}
        bool IsPlayEnabled()const{return play;}
        bool IsPauseEnabled()const{return pause;}
        bool IsPlayPauseToggleEnabled()const{return toggle;}
    };
    using C=PlaybackCommand;
    for(bool playing:{true,false}){
        assert(playback_command(Controls{false,false,true},playing)==C::toggle);
        assert(playback_command(Controls{false,false,false},playing)==C::none);
        assert(playback_command(Controls{true,true,true},playing)==(playing?C::pause:C::play));
        assert(playback_command(Controls{!playing,playing,false},playing)==(playing?C::pause:C::play));
        assert(playback_command(Controls{playing,!playing,false},playing)==C::none);
    }
    struct Partial:Controls {
        bool IsPreviousEnabled()const{throw 1;}
        bool IsNextEnabled()const{return true;}
        bool IsPlaybackPositionEnabled()const{return false;}
        bool IsPauseEnabled()const{throw 1;}
    };
    struct Info {
        Partial Controls()const{return {{false,false,true}};}
        struct Rate {
            explicit operator bool()const{return true;}
            double Value()const{return 1.5;}
        };
        Rate PlaybackRate()const{return {};}
    };
    unsigned failures=0;
    const auto partial=playback_options(Info{},true,[&](MediaReadFailure reason){
        assert(reason==MediaReadFailure::exception);++failures;
    });
    assert(!partial.previous && partial.next && partial.toggle && !partial.can_seek);
    assert(partial.rate==1.5 && failures==1);
    assert(chrome_session(L"Chrome.Default") && chrome_session(L"C:\\Chrome\\CHROME.EXE"));
    assert(!chrome_session(L"ChromeHelper.exe") && !chrome_session(L"notchrome.exe"));
    assert(browser_bridge(L"Stillbar.Chrome.Media") && browser_bridge(L"Stillbar.BrowserHost.exe"));
    const auto cent=L"CentBrowser.Profile1";
    assert(cent_browser_session(cent) && !cent_browser_session(L"CentBrowserHelper.exe"));
    using Match=SourceMatch;
    assert(source_match(cent,L"CENTBROWSER.Profile1",L"",L"chrome.exe")==Match::window);
    assert(source_match(cent,L"CentBrowser.Profile2",cent,L"chrome.exe")==Match::none);
    assert(source_match(cent,L"",L"",L"chrome.exe")==Match::none);
    assert(source_match(L"Chrome.Default",cent,L"",L"chrome.exe")==Match::none);
    assert(source_match(cent,L"",cent,L"chrome.exe")==Match::process);
    assert(source_match(L"C:\\Media\\Player.exe",L"",L"",L"PLAYER.EXE")==Match::executable);
    assert(source_match(L"Chrome.Default",L"",L"",L"chrome.exe")==Match::executable);
    assert(source_match(L"",L"",L"",L"")==Match::none);
    assert(source_match(L"music.exe",L"",L"",L"other.exe")==Match::none);
    PlaybackHistory history;
    MediaTimeline t;
    using S=PlaybackState;using R=MediaHideReason;
    assert(history.reason(S::paused,t,true,L"chrome.exe")==R::waiting_for_playback);
    history.observe(S::playing);
    assert(history.reason(S::paused,t,true,L"chrome.exe")==R::none);
    assert(history.reason(S::paused,t,true,L"Stillbar.Chrome.Media")==R::none);
    assert(history.reason(S::paused,t,true,L"Player.exe")==R::empty_timeline);
    assert(history.reason(S::stopped,t,true,L"chrome.exe")==R::stopped);
    t.end=t.position=1000;
    assert(history.reason(S::paused,t,true,L"chrome.exe")==R::ended);
    assert(!t.seek(.5));
    t.can_seek=true;
    assert(!t.seekable()); // Explicit 0..0 on an ordinary player or bridge.
    t.allow_empty_bounds=true;
    assert(t.seek(.5)==500);
    assert(t.ratio(t.seek_start())==0 && t.ratio(t.seek_end())==1);
    t.start=100;
    assert(t.seek(.5)==550 && t.seek_start()==100 && t.seek_end()==1000);
    t.start=0;
    t.minimum=200;t.maximum=800;
    assert(t.seek(-.2)==200 && t.seek(1.1)==800 && !t.seek(std::nan("")));
    t.minimum=900;assert(!t.seek(.5));

    MediaVisibility visible;using namespace std::chrono_literals;
    const auto start=MediaTimeline::Clock::time_point{};
    visible.update(R::none,start);visible.begin_transition(start);
    visible.update(R::session_lost,start+20ms);
    assert(visible.pending() && visible.remaining(start+200ms)==1300ms);
    visible.update(R::none,start+1499ms);assert(visible.visible() && !visible.pending());
    visible.update(R::closed,start+3s);visible.update(R::closed,start+3750ms);
    assert(!visible.visible() && !visible.pending());
}
static void media(){
    const auto words=parse_lyrics(L"[ar:Band]\n[03:05.33]Three\r\n[00:03.2][01:02.045]One\n[0:01]Start\n[00:92]Bad");
    assert(words.size()==4 && words[0].ms==1000 && words[1].ms==3200 && words[2].ms==62045);
    assert(words[2].text==L"One" && words[3].text==L"Three" && words[3].ms==185330);
    assert(parse_lyrics(L"\n[X:Y]\n[100000:00.123]\n[:3]\n[12:23.x]").empty());
    MediaTimeline t;t.start=100;t.end=1100;
    assert(t.ratio(42)==0 && t.ratio(600)==.5 && t.ratio(1200)==1);
    std::array<MediaCandidate,2> sources{{{8,true,true},{9,true,true}}};
    assert(choose_media_source(sources,0,9,8).active==9);
    assert(choose_media_source(sources,8,9,9).active==8);
    std::array<MediaCandidate,3> tabs{{{1,true,false,true},{2,true,false,true},{3,true,false,false}}};
    assert(choose_media_source(tabs,0,2,1).active==2);
    assert(choose_media_source(tabs,0,3,2).active==2);
    assert(choose_media_source(tabs,3,2,1).active==3);
    tabs[2].playing=false;
    assert(choose_media_source(tabs,3,2,1).active==2);
    tabs[1].playing=tabs[0].playing=false;
    tabs[0].resumable=true;
    assert(choose_media_source(tabs,0,3,2).active==1);
}
int main(){controls();visibility();scenarios();compact_layout();compact_clock_fade();occupied_taskbar();device_levels();battery_reports();media();browser_playback();std::cout<<"Stillbar behavior tests passed\n";}
