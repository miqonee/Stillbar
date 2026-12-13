#pragma once
#include "async_tasks.hpp"
#include "protocol.hpp"
#include "media_timeline.hpp"
#include "media_selection.hpp"
#include "media_lifecycle.hpp"
#include "media_observation.hpp"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>
#pragma push_macro("GetCurrentTime")
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.h>
#pragma pop_macro("GetCurrentTime")
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace islands {
struct MediaSourceInfo {
    std::uint64_t id=0;std::wstring name,title,app_id;
    bool operator==(const MediaSourceInfo&)const=default;
};
struct MediaSnapshot {
    bool available=false,visible=false,playing=false,previous=false,next=false,toggle=false;
    bool timeline_valid=false,played=false,hide_pending=false;
    bool playback_valid=false;
    std::uint64_t read_failures=0;
    std::uint64_t manual_losses=0,source_requests=0;
    HRESULT read_error=S_OK;
    PlaybackState playback=PlaybackState::closed;
    MediaHideReason hide_reason=MediaHideReason::waiting_for_playback;
    std::wstring title,artist;
    std::uint64_t artwork_revision=0,media_revision=0,selected_source=0,active_source=0;
    bool seek_pending=false,seek_failed=false;
    MediaTimeline timeline;
    std::vector<MediaSourceInfo> sources;
    winrt::Windows::Storage::Streams::IRandomAccessStream thumbnail{nullptr};
    // The clock and seek thumb move independently of the taskbar layout.
    bool same_presentation(const MediaSnapshot& other)const {
        return visible==other.visible && available==other.available &&
            playing==other.playing && playback_valid==other.playback_valid &&
            previous==other.previous && next==other.next && toggle==other.toggle &&
            seek_pending==other.seek_pending && seek_failed==other.seek_failed &&
            media_revision==other.media_revision && artwork_revision==other.artwork_revision &&
            active_source==other.active_source && selected_source==other.selected_source &&
            title==other.title && artist==other.artist && sources==other.sources;
    }
};
enum class MediaAction {previous,toggle,next};
struct MediaCommands {
    DWORD settings_process=0;
    HWND taskbar=nullptr;
    SharedState* shared=nullptr;
    std::function<void(MediaAction)> action;
    std::function<void(std::int64_t,std::uint64_t)> seek;
    std::function<void(std::uint64_t)> select_source;
    std::function<void(bool)> browse_sources;
    std::function<void()> open_source;
    std::function<void(bool)> visualizer_request;
    std::function<float()> audio_level;
};

// Media events may arrive on different threads. Only the first event posts
// to the dispatcher. One refresh handles all changes accumulated until then.
class MediaChanges {
    std::atomic_uint pending_{0};
public:
    enum Change:unsigned { timeline_change=1,session_change=2,metadata_change=4 };
    bool post(Change change)noexcept{return pending_.fetch_or(change)==0;}
    unsigned take()noexcept{return pending_.exchange(0);}
};

class MediaService : public std::enable_shared_from_this<MediaService> {
    using Manager=winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
    using Session=winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
    using PlaybackInfo=winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo;
    struct Source {
        Session session{nullptr};MediaSourceInfo info;
        winrt::event_token metadata_token{},playback_token{};
        winrt::Windows::Foundation::IAsyncInfo loading{nullptr};
        bool dirty=true;
        PlaybackHistory history;
    };
    // Event handlers can still hold a strong reference while close() revokes
    // subscriptions. Do not clear the dispatcher underneath an in-flight post.
    const winrt::Windows::UI::Core::CoreDispatcher dispatcher_;
    std::shared_ptr<AsyncTasks> tasks_;
    std::function<void(MediaSnapshot)> changed_;
    Manager manager_{nullptr};Session session_{nullptr};
    winrt::event_token current_token_{},sessions_token_{},timeline_token_{},loss_tick_{};
    winrt::Windows::UI::Xaml::DispatcherTimer loss_timer_{nullptr};
    winrt::Windows::UI::Xaml::DispatcherTimer retry_timer_{nullptr};
    winrt::event_token retry_tick_{};
    winrt::Windows::UI::Xaml::DispatcherTimer resync_timer_{nullptr};
    winrt::event_token resync_tick_{};
    std::uint64_t last_refresh_=0;
    unsigned empty_reads_=0,manager_failures_=0;
    bool retry_metadata_=false;
    winrt::Windows::Foundation::IAsyncInfo metadata_operation_{nullptr};
    MediaSnapshot snapshot_;
    std::vector<Source> sources_;
    std::uint64_t generation_=0,artwork_revision_=0,next_source_=0,selected_source_=0;
    using enum MediaChanges::Change;
    std::atomic_bool closed_{false};
    MediaChanges changes_;
    bool browsing_=false,starting_=false;
    MediaVisibility visibility_;
    std::wstring preferred_;
    winrt::Windows::UI::Xaml::DispatcherTimer sleep_{nullptr};
    winrt::event_token sleep_tick_{};
    std::wstring sleep_track_;
    std::uint64_t sleep_source_=0;
    bool end_of_track_=false;
    std::function<void()> finished_;

    Source* find_source(std::uint64_t id){for(auto& source:sources_)if(source.info.id==id)return &source;return nullptr;}
    void publish() {
        if(closed_ || !changed_)return;
        update_visibility();
        snapshot_.sources.clear();for(const auto& source:sources_)snapshot_.sources.push_back(source.info);
        snapshot_.selected_source=selected_source_;changed_(snapshot_);
    }
    void update_visibility() {
        auto source=find_source(snapshot_.active_source);
        if(source && snapshot_.available && snapshot_.playback_valid)source->history.observe(snapshot_.playback);
        const auto reason=source && snapshot_.available?(snapshot_.playback_valid?source->history.reason(snapshot_.playback,snapshot_.timeline,snapshot_.timeline_valid,source->info.app_id):MediaHideReason::unavailable):MediaHideReason::session_lost;
        visibility_.update(reason);
        snapshot_.visible=visibility_.visible();snapshot_.hide_reason=reason;snapshot_.hide_pending=visibility_.pending();
        if(!snapshot_.visible && source)source->history.confirm_hidden(reason);
        snapshot_.played=source && source->history.played();
        if(loss_timer_)loss_timer_.Stop();
        if(!visibility_.pending())return;
        if(!loss_timer_){
            loss_timer_=winrt::Windows::UI::Xaml::DispatcherTimer{};const auto weak=weak_from_this();
            loss_tick_=loss_timer_.Tick([weak](auto&&,auto&&){if(auto self=weak.lock();self && !self->closed_){self->loss_timer_.Stop();self->refresh(false);}});
        }
        loss_timer_.Interval(visibility_.remaining());loss_timer_.Start();
    }
    void retry(HRESULT error,bool metadata=false) {
        ++snapshot_.read_failures;snapshot_.read_error=error;
        if(metadata)retry_metadata_=true;
        if(!retry_timer_){
            retry_timer_=winrt::Windows::UI::Xaml::DispatcherTimer{};const auto weak=weak_from_this();
            retry_tick_=retry_timer_.Tick([weak](auto&&,auto&&){if(auto self=weak.lock();self && !self->closed_){
                self->retry_timer_.Stop();
                const bool read=self->retry_metadata_;self->retry_metadata_=false;
                if(self->manager_)self->refresh(read);else self->start();
            }});
        }
        if(!retry_timer_.IsEnabled()){retry_timer_.Interval(std::chrono::milliseconds(1000));retry_timer_.Start();}
    }
    void watch_sessions() {
        // SessionsChanged can be lost on browser restart or resume. Recheck
        // the list occasionally without re-reading unchanged artwork.
        if(resync_timer_)return;
        resync_timer_=winrt::Windows::UI::Xaml::DispatcherTimer{};
        resync_tick_=resync_timer_.Tick([weak=weak_from_this()](auto&&,auto&&){
            if(auto self=weak.lock();self && !self->closed_ && GetTickCount64()-self->last_refresh_>=4000)
                self->refresh(false);
        });
        resync_timer_.Interval(std::chrono::seconds(5));resync_timer_.Start();
    }
    void detach_session() noexcept {
        try{if(session_ && timeline_token_.value)session_.TimelinePropertiesChanged(timeline_token_);}catch(...){}
        timeline_token_={};session_=nullptr;
        retry_metadata_=false;empty_reads_=0;
        ++generation_;
        if(metadata_operation_)try{metadata_operation_.Cancel();}catch(...){}
        metadata_operation_=nullptr;
    }
    void detach_manager() noexcept {
        try{if(manager_ && current_token_.value)manager_.CurrentSessionChanged(current_token_);}catch(...){}
        try{if(manager_ && sessions_token_.value)manager_.SessionsChanged(sessions_token_);}catch(...){}
        current_token_={};sessions_token_={};manager_=nullptr;manager_failures_=0;
    }
    static std::wstring source_name(const winrt::hstring& id) {
        if(const auto browser=browser_bridge(id))return std::wstring(browser->label)+L" · Stillbar Media";
        if(cent_browser_session(id))return L"Cent Browser";
        if(chrome_session(id))return L"Google Chrome";
        try{const auto info=winrt::Windows::ApplicationModel::AppInfo::GetFromAppUserModelId(id);if(info)if(const auto display=info.DisplayInfo()){const auto name=display.DisplayName();if(!name.empty())return std::wstring(name);}}catch(...){}
        const auto file=std::filesystem::path(std::wstring(id)).filename().stem().wstring();
        const auto separator=file.find_first_of(L"._!");return file.substr(0,separator);
    }
    void flush_changes() noexcept {
        const auto flags=changes_.take();
        if(closed_ || !flags)return;
        // Frequent position reports from a playing tab need no enumeration
        // of other sessions. A real state or source change always takes priority.
        if(flags==timeline_change && session_ && snapshot_.playing && snapshot_.playback_valid &&
           GetTickCount64()-last_refresh_<4000){
            try{
                if(playback_state(session_.GetPlaybackInfo())==PlaybackState::playing){
                    update_timeline();publish();return;
                }
            }catch(...){}
        }
        refresh((flags&metadata_change)!=0);
    }
    void queue_refresh(MediaChanges::Change change=session_change) noexcept {
        if(closed_ || !changes_.post(change))return;
        const auto weak=weak_from_this();
        try{
            dispatcher_.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low,[weak]{
                if(auto self=weak.lock())self->flush_changes();
            });
        }catch(...){changes_.take();}
    }
    void queue_source(std::uint64_t id) noexcept {
        if(closed_)return;const auto weak=weak_from_this();
        try{dispatcher_.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low,[weak,id]{if(auto self=weak.lock();self && !self->closed_)if(auto source=self->find_source(id)){
            source->dirty=true;
            self->queue_refresh(source->session==self->session_?metadata_change:session_change);
        }});}catch(...){}
    }
    static void unsubscribe(Source& source) noexcept {
        try{if(source.metadata_token.value)source.session.MediaPropertiesChanged(source.metadata_token);}catch(...){}
        try{if(source.playback_token.value)source.session.PlaybackInfoChanged(source.playback_token);}catch(...){}
        try{if(source.loading)source.loading.Cancel();}catch(...){}
    }
    void sync_sources() {
        const auto current=manager_.GetSessions();
        if(!current)throw winrt::hresult_error(E_PENDING);
        for(auto item=sources_.begin();item!=sources_.end();){
            bool present=false;for(const auto& value:current)if(value==item->session){present=true;break;}
            if(present){++item;continue;}
            unsubscribe(*item);
            item=sources_.erase(item);
        }
        for(const auto& value:current)try{
            if(!value)continue;
            bool known=false;for(const auto& source:sources_)if(source.session==value){known=true;break;}
            if(known)continue;
            Source source;source.session=value;source.info.id=++next_source_;source.info.name=L"Медиаплеер";
            sources_.push_back(std::move(source));
        }catch(...){retry(winrt::to_hresult());}
        for(auto& source:sources_)if(source.info.app_id.empty())try{
            const auto id=source.session.SourceAppUserModelId();source.info.app_id=id;
            if(!id.empty()){const auto name=source_name(id);if(!name.empty())source.info.name=name;}
        }catch(...){retry(winrt::to_hresult());}
        for(auto& source:sources_)try{
            const auto id=source.info.id;const auto weak=weak_from_this();
            if(!source.metadata_token.value)source.metadata_token=source.session.MediaPropertiesChanged([weak,id](auto&&,auto&&){if(auto self=weak.lock())self->queue_source(id);});
            // Coalesce playback bursts with the session refresh. It first drops
            // stale sessions and then reads playback and history once per source.
            if(!source.playback_token.value)source.playback_token=source.session.PlaybackInfoChanged([weak](auto&&,auto&&){if(auto self=weak.lock())self->queue_refresh();});
        }catch(...){retry(winrt::to_hresult());}
        if(selected_source_ && !find_source(selected_source_)){++snapshot_.manual_losses;selected_source_=0;}
    }
    winrt::fire_and_forget load_source_title(std::uint64_t id) {
        const auto held=shared_from_this();auto work=tasks_->begin();if(!work)co_return;
        try{
            auto source=find_source(id);if(!source || source->loading || !browsing_)co_return;
            auto operation=source->session.TryGetMediaPropertiesAsync();source->loading=operation;source->dirty=false;work.track(operation);
            const auto properties=co_await operation;
            if(closed_)co_return;
            if(!properties)throw winrt::hresult_error(E_PENDING);
            if(auto current=find_source(id)){
                current->loading=nullptr;
                if(current->session==session_)co_return;
                current->info.title=properties.Title();
                if(browsing_){publish();if(current->dirty)load_source_title(id);}
            }
        }catch(...){if(!closed_)if(auto source=find_source(id)){source->loading=nullptr;source->dirty=true;}}
    }
    void update_playback(PlaybackInfo playback=nullptr,std::optional<PlaybackState> observed=std::nullopt) {
        snapshot_.playback_valid=false;
        if(!session_)return;if(!playback)playback=session_.GetPlaybackInfo();const auto state=observed?observed:playback_state(playback);
        if(!state){retry(E_PENDING);return;}
        if(*state==PlaybackState::changing && snapshot_.playback!=PlaybackState::changing)visibility_.begin_transition(MediaTimeline::Clock::now(),true);
        snapshot_.playback_valid=true;snapshot_.playback=*state;snapshot_.playing=snapshot_.playback==PlaybackState::playing;
        const auto options=playback_options(playback,snapshot_.playing,[this](MediaReadFailure failure){retry(failure==MediaReadFailure::missing?E_PENDING:static_cast<HRESULT>(winrt::to_hresult()));});
        snapshot_.previous=options.previous;snapshot_.next=options.next;snapshot_.toggle=options.toggle;
        snapshot_.timeline.playing=snapshot_.playing;snapshot_.timeline.can_seek=options.can_seek;snapshot_.timeline.rate=options.rate;
        const auto source=find_source(snapshot_.active_source);
        snapshot_.timeline.allow_empty_bounds=source && chrome_session(source->info.app_id);
    }
    void update_timeline() noexcept {
        try{
            if(!session_)return;const auto value=session_.GetTimelineProperties();if(!value){snapshot_.timeline_valid=false;retry(E_PENDING);return;}auto& timeline=snapshot_.timeline;
            timeline.start=value.StartTime().count();timeline.end=value.EndTime().count();timeline.minimum=value.MinSeekTime().count();timeline.maximum=value.MaxSeekTime().count();timeline.position=value.Position().count();timeline.observed=MediaTimeline::Clock::now();
            snapshot_.timeline_valid=true;
            const auto updated=value.LastUpdatedTime(),now=winrt::clock::now();
            if(timeline.playing && updated.time_since_epoch().count()>0 && now>updated && timeline.known_duration()){
                timeline.observed-=std::chrono::duration_cast<MediaTimeline::Clock::duration>(now-updated);timeline.position=timeline.current();timeline.observed=MediaTimeline::Clock::now();
            }
        }catch(...){snapshot_.timeline_valid=false;retry(winrt::to_hresult());}
    }
    void new_track() {
        ++snapshot_.media_revision;
        snapshot_.seek_pending=snapshot_.seek_failed=false;
        snapshot_.thumbnail=nullptr;snapshot_.artwork_revision=++artwork_revision_;
    }
    winrt::fire_and_forget load_metadata(Session session,std::uint64_t generation) {
        const auto held=shared_from_this();auto work=tasks_->begin();if(!work)co_return;
        try{
            auto operation=session.TryGetMediaPropertiesAsync();metadata_operation_=operation;work.track(operation);const auto properties=co_await operation;
            if(closed_ || generation!=generation_)co_return;
            if(!properties)throw winrt::hresult_error(E_PENDING);
            const std::wstring title(properties.Title()),artist(properties.Artist());
            // Chrome sometimes returns an empty object before publishing the
            // new title. Keep the previous caption only during a bounded retry.
            const auto source=find_source(snapshot_.active_source);
            if(title.empty() && source && (chrome_session(source->info.app_id) || browser_bridge(source->info.app_id))){
                if(empty_reads_<3){++empty_reads_;metadata_operation_=nullptr;retry(E_PENDING,true);co_return;}
            }
            if(!title.empty())empty_reads_=0;
            retry_metadata_=false;
            const bool changed=title!=snapshot_.title || artist!=snapshot_.artist;
            if(changed){new_track();if(!title.empty())visibility_.begin_transition(MediaTimeline::Clock::now(),true);}
            snapshot_.title=title;snapshot_.artist=artist;
            if(source){source->info.title=title;source->dirty=false;}
            if(changed)publish();
            if(generation!=generation_ || closed_)co_return;
            winrt::Windows::Storage::Streams::IRandomAccessStream stream{nullptr};
            bool no_image=false;
            try{
                if(const auto thumbnail=properties.Thumbnail()){
                    auto read=thumbnail.OpenReadAsync();metadata_operation_=read;work.track(read);stream=co_await read;
                }else no_image=true;
            }catch(...){}
            if(closed_ || generation!=generation_)co_return;
            metadata_operation_=nullptr;
            if(stream || (no_image && snapshot_.thumbnail)){
                snapshot_.thumbnail=stream;snapshot_.artwork_revision=++artwork_revision_;publish();
            }
        }catch(...){if(!closed_ && generation==generation_){metadata_operation_=nullptr;retry(winrt::to_hresult(),true);}}
    }
    void defer_loss() {
        if(session_){detach_session();++snapshot_.media_revision;}
        snapshot_.timeline.playing=false;
        snapshot_.available=false;snapshot_.playback_valid=false;snapshot_.playing=false;snapshot_.playback=PlaybackState::closed;snapshot_.active_source=0;publish();
    }
    void refresh(bool metadata) noexcept {
        try{
            if(closed_ || !manager_)return;
            last_refresh_=GetTickCount64();
            const auto weak=weak_from_this();
            try{if(!current_token_.value)current_token_=manager_.CurrentSessionChanged([weak](auto&&,auto&&){if(auto self=weak.lock())self->queue_refresh();});}catch(...){retry(winrt::to_hresult());}
            try{if(!sessions_token_.value)sessions_token_=manager_.SessionsChanged([weak](auto&&,auto&&){if(auto self=weak.lock())self->queue_refresh();});}catch(...){retry(winrt::to_hresult());}
            try{sync_sources();manager_failures_=0;}
            catch(...){
                // A dead GSMTC manager cannot send a future SessionsChanged.
                // Let a short outage recover without throwing away the session.
                if(++manager_failures_>=3)detach_manager();
                throw;
            }
            Session system_current{nullptr};
            try{system_current=manager_.GetCurrentSession();}catch(...){retry(winrt::to_hresult());}
            std::vector<MediaCandidate> candidates;candidates.reserve(sources_.size());
            std::vector<PlaybackInfo> observations;observations.reserve(sources_.size());std::vector<std::optional<PlaybackState>> states;states.reserve(sources_.size());std::uint64_t current_id=0,previous_id=0;
            for(auto& source:sources_){
                bool playing=false,resumable=false;PlaybackInfo info{nullptr};std::optional<PlaybackState> observed;
                try{
                    info=source.session.GetPlaybackInfo();
                    if(const auto state=playback_state(info)){
                        observed=state;
                        source.history.observe(*state);playing=*state==PlaybackState::playing;
                        if(!playing && source.history.played() &&
                           (*state==PlaybackState::paused || *state==PlaybackState::changing)){
                            MediaTimeline timeline;bool valid=false;
                            if(const auto value=source.session.GetTimelineProperties()){timeline.start=value.StartTime().count();timeline.end=value.EndTime().count();timeline.position=value.Position().count();valid=true;}
                            const auto reason=source.history.reason(*state,timeline,valid,source.info.app_id);resumable=reason==MediaHideReason::none || (reason==MediaHideReason::changing && !visibility_.expired());
                        }
                    }else retry(E_PENDING);
                }catch(...){retry(winrt::to_hresult());}
                const bool preferred=!preferred_.empty() && !_wcsicmp(source.info.app_id.c_str(),preferred_.c_str());
                observations.push_back(info);states.push_back(observed);
                candidates.push_back({source.info.id,playing,resumable,preferred});
                if(source.session==system_current)current_id=source.info.id;
                if(source.session==session_)previous_id=source.info.id;
            }
            const auto selection=choose_media_source(candidates,selected_source_,current_id,previous_id);selected_source_=selection.requested;
            snapshot_.active_source=selection.active;
            Session current{nullptr};if(const auto selected=find_source(selection.active))current=selected->session;
            if(!current){defer_loss();return;}
            if(loss_timer_)loss_timer_.Stop();
            if(current!=session_){
                detach_session();session_=current;metadata=true;
                new_track();snapshot_.title=find_source(selection.active)->info.title;snapshot_.artist.clear();
                visibility_.begin_transition(MediaTimeline::Clock::now(),true);snapshot_.timeline=MediaTimeline{};snapshot_.timeline_valid=false;
            }
            if(!timeline_token_.value)try{timeline_token_=session_.TimelinePropertiesChanged([weak](auto&&,auto&&){if(auto self=weak.lock())self->queue_refresh(timeline_change);});}catch(...){retry(winrt::to_hresult());}
            snapshot_.available=true;
            if(metadata){
                ++generation_;retry_metadata_=false;
                if(metadata_operation_)try{metadata_operation_.Cancel();}catch(...){}
                metadata_operation_=nullptr;
            }
            PlaybackInfo observation{nullptr};std::optional<PlaybackState> state;for(std::size_t index=0;index<candidates.size();++index)if(candidates[index].id==selection.active){observation=observations[index];state=states[index];break;}
            if(observation && state)update_playback(observation,state);else{snapshot_.playback_valid=false;snapshot_.playing=false;retry(E_PENDING);}
            update_timeline();publish();if(metadata)load_metadata(current,generation_);
            if(browsing_)for(auto& source:sources_)if(source.session!=session_ && source.dirty && !source.loading)load_source_title(source.info.id);
        }catch(...){snapshot_.playback_valid=false;retry(winrt::to_hresult(),metadata);try{publish();}catch(...){}}
    }
public:
    const MediaSnapshot& snapshot()const{return snapshot_;}
    MediaService(winrt::Windows::UI::Core::CoreDispatcher dispatcher,std::shared_ptr<AsyncTasks> tasks,std::function<void(MediaSnapshot)> changed):dispatcher_(dispatcher),tasks_(std::move(tasks)),changed_(std::move(changed)){}
    winrt::fire_and_forget start() {
        if(closed_ || starting_ || manager_)co_return;starting_=true;
        const auto held=shared_from_this();auto work=tasks_->begin();if(!work)co_return;
        try{auto request=Manager::RequestAsync();work.track(request);auto manager=co_await request;if(closed_)co_return;if(!manager)throw winrt::hresult_error(E_PENDING);manager_=manager;watch_sessions();refresh(true);
        }catch(...){if(!closed_)retry(winrt::to_hresult(),true);}starting_=false;
    }
    void prefer(const wchar_t* app){
        if(preferred_==app)return;
        preferred_=app;
        if(manager_)queue_refresh();
    }
    void schedule(unsigned minutes,std::function<void()> finished){
        if(sleep_)sleep_.Stop();
        finished_=std::move(finished);
        if(!minutes)return;
        end_of_track_=minutes==1;
        if(end_of_track_ && (!snapshot_.visible || !snapshot_.timeline.known_duration()))return;
        sleep_track_=snapshot_.title;sleep_source_=snapshot_.active_source;
        if(!sleep_){
            sleep_=winrt::Windows::UI::Xaml::DispatcherTimer{};
            sleep_tick_=sleep_.Tick([weak=weak_from_this()](auto&&,auto&&){
                if(const auto self=weak.lock();self && !self->closed_){
                    const auto& track=self->snapshot_;
                    if(self->end_of_track_ && track.active_source==self->sleep_source_ &&
                       track.title==self->sleep_track_ && track.visible && track.timeline.known_duration() &&
                       track.timeline.current()<track.timeline.end-1500000)return;
                    self->sleep_.Stop();
                    if(track.playing && (!self->end_of_track_ || track.active_source==self->sleep_source_))self->pause();
                    if(self->finished_)self->finished_();
                }
            });
        }
        sleep_.Interval(end_of_track_?std::chrono::milliseconds(125):std::chrono::milliseconds(minutes*60000LL));sleep_.Start();
    }
    void pause(){act(MediaAction::toggle,true);}
    void browse_sources(bool enabled)noexcept{try{if(closed_)return;browsing_=enabled;if(enabled){sync_sources();publish();for(auto& source:sources_)if(source.session!=session_)load_source_title(source.info.id);}}catch(...){}}
    void select_source(std::uint64_t id)noexcept{try{if(closed_)return;if(id && !find_source(id))return;++snapshot_.source_requests;selected_source_=id;refresh(true);}catch(...){}}
    void seek_elapsed(std::int64_t elapsed,std::uint64_t revision,std::uint64_t source) {
        if(closed_ || revision!=snapshot_.media_revision || source!=snapshot_.active_source)return;
        const auto& timeline=snapshot_.timeline;
        const double ratio=timeline.known_duration()?static_cast<double>(static_cast<long double>(elapsed)/(static_cast<long double>(timeline.end)-timeline.start)):0;
        if(const auto target=timeline.seek(ratio))seek(*target,revision);
    }
    winrt::fire_and_forget act(MediaAction action,bool pause_only=false) {
        const auto held=shared_from_this();auto work=tasks_->begin();if(!work)co_return;
        const auto session=session_;
        if(closed_ || !session || !snapshot_.visible || !snapshot_.available || !snapshot_.playback_valid)co_return;
        try{
            if(action==MediaAction::toggle){
                const auto info=session.GetPlaybackInfo();
                const auto state=playback_state(info);
                if(!state){queue_refresh();co_return;}
                const bool playing=*state==PlaybackState::playing;
                if(pause_only && !playing)co_return;
                const auto controls=info.Controls();
                const auto request=playback_command(controls,playing);
                if(request==PlaybackCommand::none){queue_refresh();co_return;}
                const auto revision=snapshot_.media_revision;
                bool accepted=false;
                try{
                    const auto operation=request==PlaybackCommand::pause?session.TryPauseAsync():
                        request==PlaybackCommand::play?session.TryPlayAsync():session.TryTogglePlayPauseAsync();
                    work.track(operation);accepted=co_await operation;
                }catch(const winrt::hresult_error&){}
                if(!accepted && !closed_ && session==session_ && revision==snapshot_.media_revision &&
                   request!=PlaybackCommand::toggle && controls.IsPlayPauseToggleEnabled() &&
                   playback_state(session.GetPlaybackInfo())==state){
                    const auto fallback=session.TryTogglePlayPauseAsync();work.track(fallback);co_await fallback;
                }
            }else{
                if(action==MediaAction::previous?!snapshot_.previous:!snapshot_.next)co_return;
                visibility_.begin_transition(MediaTimeline::Clock::now(),true);
                const auto operation=action==MediaAction::previous?session.TrySkipPreviousAsync():session.TrySkipNextAsync();
                work.track(operation);co_await operation;
            }
        }catch(...){}
        if(!closed_ && session==session_)queue_refresh(action==MediaAction::toggle?session_change:metadata_change);
    }
    winrt::fire_and_forget seek(std::int64_t position,std::uint64_t revision) {
        const auto held=shared_from_this();auto work=tasks_->begin();if(!work)co_return;
        try{
            if(closed_ || !session_ || !snapshot_.visible || !snapshot_.available || revision!=snapshot_.media_revision || snapshot_.seek_pending)co_return;
            update_playback();update_timeline();
            if(!snapshot_.playback_valid || !snapshot_.timeline_valid){snapshot_.seek_failed=true;publish();co_return;}
            const auto target=snapshot_.timeline.seek(snapshot_.timeline.ratio(position));
            if(!target){snapshot_.seek_failed=true;publish();co_return;}
            snapshot_.seek_pending=true;snapshot_.seek_failed=false;publish();const auto operation=session_.TryChangePlaybackPositionAsync(*target);work.track(operation);const auto accepted=co_await operation;
            if(closed_ || revision!=snapshot_.media_revision)co_return;snapshot_.seek_pending=false;snapshot_.seek_failed=!accepted;refresh(false);
        }catch(...){if(!closed_ && revision==snapshot_.media_revision){snapshot_.seek_pending=false;snapshot_.seek_failed=true;publish();}}
    }
    void close() noexcept {
        closed_=true;++generation_;detach_session();
        try{if(sleep_){sleep_.Stop();sleep_.Tick(sleep_tick_);}}catch(...){}sleep_=nullptr;finished_={};
        detach_manager();
        try{if(loss_timer_){loss_timer_.Stop();loss_timer_.Tick(loss_tick_);}}catch(...){}
        try{if(retry_timer_){retry_timer_.Stop();retry_timer_.Tick(retry_tick_);}}catch(...){}retry_timer_=nullptr;
        try{if(resync_timer_){resync_timer_.Stop();resync_timer_.Tick(resync_tick_);}}catch(...){}resync_timer_=nullptr;
        for(auto& source:sources_)unsubscribe(source);
        sources_.clear();loss_timer_=nullptr;metadata_operation_=nullptr;snapshot_=MediaSnapshot{};changed_={};tasks_->close();
    }
};
}
