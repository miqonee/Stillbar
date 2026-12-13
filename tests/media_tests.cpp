#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "media.hpp"
#include <cassert>
#include <iostream>
#include <thread>

using namespace islands;

static void coalesce_updates(){
    using enum MediaChanges::Change;
    MediaChanges changes;
    std::atomic_uint posts=0;
    const auto burst=[&](MediaChanges::Change event){
        for(int n=0;n<1000;++n)if(changes.post(event))++posts;
    };
    {
        std::jthread playback(burst,session_change),timeline(burst,timeline_change),metadata(burst,metadata_change);
    }
    assert(posts==1 && changes.take()==(timeline_change|session_change|metadata_change));
    assert(!changes.take() && changes.post(timeline_change) && changes.take()==timeline_change);
    std::cout<<"PASS: 3000 concurrent media events, one refresh, no change type lost\n";
}

int main(){
    coalesce_updates();
    MediaSnapshot baseline;
    baseline.visible=baseline.available=baseline.playing=baseline.playback_valid=true;
    baseline.title=L"Radio";baseline.artist=L"Artist";
    baseline.active_source=1;
    baseline.sources.push_back({1,L"Chrome",baseline.title,L"chrome.exe"});
    auto tick=baseline;
    tick.timeline.position+=10000;
    tick.timeline.end=200000000;
    tick.timeline.playing=tick.timeline.can_seek=true;
    tick.timeline.rate=1.25;
    tick.timeline_valid=true;
    ++tick.read_failures;
    assert(tick.same_presentation(baseline));

    const auto changes=[&](auto member,auto value){
        auto next=tick;
        next.*member=value;
        assert(!next.same_presentation(baseline));
    };
    changes(&MediaSnapshot::visible,false);
    changes(&MediaSnapshot::available,false);
    changes(&MediaSnapshot::playback_valid,false);
    changes(&MediaSnapshot::playing,false);
    changes(&MediaSnapshot::previous,true);
    changes(&MediaSnapshot::next,true);
    changes(&MediaSnapshot::toggle,true);
    changes(&MediaSnapshot::seek_pending,true);
    changes(&MediaSnapshot::seek_failed,true);
    changes(&MediaSnapshot::title,L"Another track");
    changes(&MediaSnapshot::artist,L"Another artist");
    changes(&MediaSnapshot::media_revision,2u);
    changes(&MediaSnapshot::artwork_revision,1u);
    changes(&MediaSnapshot::active_source,2u);
    changes(&MediaSnapshot::selected_source,1u);
    tick.sources.front().title=L"Replacement tab";
    assert(!tick.same_presentation(baseline));
    std::cout<<"PASS: timeline-only updates and player refresh conditions\n";
}
