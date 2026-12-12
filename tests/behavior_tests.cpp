#include "behavior.hpp"
#include "media_selection.hpp"
#include "media_timeline.hpp"
#include <cassert>
#include <iostream>
#include <set>
#include <limits>

using namespace islands;

static void controls(){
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
    assert(rule_for(L"code.exe=2;game.exe=4",L"CODE.EXE",minimal)==work);
    assert(rule_for(L"code.exe=2;game.exe=4",L"game.exe",minimal)==gaming);
    assert(rule_for(L"code.exe=8;bad;game.exe=4",L"code.exe",minimal)==minimal);
    assert(rule_for(L"othercode.exe=2",L"code.exe",work)==work);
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
}
int main(){controls();visibility();scenarios();media();std::cout<<"Stillbar behavior tests passed\n";}
