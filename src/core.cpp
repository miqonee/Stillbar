#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "module_lifetime.hpp"
#include "protocol.hpp"
#include <ocidl.h>
#include <xamlom.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>
#include "islands_view.hpp"
#include "dock.hpp"
#include "element_diagnostics.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <fstream>
#include <filesystem>
#include <tlhelp32.h>

namespace wux = winrt::Windows::UI::Xaml;
namespace controls = wux::Controls;
namespace animation = wux::Media::Animation;
using winrt::Windows::Foundation::TimeSpan;

namespace {
struct HandleCloser { void operator()(void* value) const { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); } };
using Handle = std::unique_ptr<void, HandleCloser>;
struct Runtime;
struct WaitContext {std::shared_ptr<Runtime> runtime;HMODULE module=nullptr;};
std::shared_ptr<Runtime> runtime;
std::mutex runtime_mutex;

struct Runtime : std::enable_shared_from_this<Runtime> {
    Handle mapping;
    Handle changed;
    Handle command;
    Handle owner;
    Handle restored{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    Handle registration;
    islands::SharedState* shared = nullptr;
    winrt::com_ptr<IXamlDiagnostics> diagnostics;
    winrt::com_ptr<IVisualTreeService> service;
    winrt::com_ptr<IVisualTreeServiceCallback2> callback;
    wux::FrameworkElement frame{nullptr};
    controls::Grid grid{nullptr};
    animation::Storyboard storyboard{nullptr};
    wux::DispatcherTimer timer{nullptr};
    winrt::event_token tick_token{};
    wux::DispatcherTimer readiness_timer{nullptr};
    winrt::event_token readiness_tick{};
    std::vector<winrt::weak_ref<wux::FrameworkElement>> candidates;
    std::atomic<DWORD> discovery_thread{0};
    std::chrono::steady_clock::time_point readiness_started{};
    std::wstring missing_part=L"TaskbarFrame";
    unsigned readiness_checks=0;
    winrt::Windows::Foundation::IInspectable original_local{nullptr};
    wux::CornerRadius original_effective{};
    std::atomic_bool stopping{false};
    bool discovery_finished = false;
    bool applied_checked = false;
    std::shared_ptr<islands::IslandsView> view;
    struct Panel {
        HWND window;
        wux::FrameworkElement root;
        std::shared_ptr<islands::IslandsView> item;
    };
    std::vector<Panel> panels;
    Handle dock_changed{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
    std::mutex dock_mutex;
    islands::dock::Bars dock_bars{};
    std::atomic<unsigned> extended_displays{0};
    void dock_targets(islands::dock::Bars next){
        std::lock_guard lock(dock_mutex);
        if(dock_bars==next)return;
        dock_bars=next;
        if(dock_changed)SetEvent(dock_changed.get());
    }
    islands::MediaCommands panel_commands;
    islands::Settings panel_settings;
    std::shared_ptr<islands::MediaService> media;
    std::vector<std::shared_ptr<islands::AsyncTasks>> tasks;

    ~Runtime() { if (shared) UnmapViewOfFile(shared); }
    void report(islands::Phase phase, HRESULT result, const wchar_t* detail) {
        if (!shared) return;
        wcsncpy_s(shared->detail, detail, _TRUNCATE);
        InterlockedExchange(&shared->result, result);
        InterlockedExchange(&shared->phase, static_cast<LONG>(phase));
        SetEvent(changed.get());
    }
    bool connect() {
        const auto pid = GetCurrentProcessId();
        mapping.reset(OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, islands::object_name(pid,L".state").c_str()));
        if (!mapping) return false;
        shared = static_cast<islands::SharedState*>(MapViewOfFile(mapping.get(), FILE_MAP_ALL_ACCESS, 0, 0, sizeof(islands::SharedState)));
        if (!shared || shared->magic != islands::protocol_magic || shared->version != islands::protocol_version) return false;
        changed.reset(OpenEventW(EVENT_MODIFY_STATE, FALSE, islands::object_name(pid,L".changed").c_str()));
        command.reset(OpenEventW(SYNCHRONIZE, FALSE, islands::object_name(pid,L".command").c_str()));
        owner.reset(OpenProcess(SYNCHRONIZE, FALSE, shared->controller_pid));
        return changed && command && owner;
    }
    static bool same(wux::CornerRadius a, wux::CornerRadius b) {
        return a.TopLeft==b.TopLeft && a.TopRight==b.TopRight && a.BottomLeft==b.BottomLeft && a.BottomRight==b.BottomRight;
    }
    bool local_unchanged() {
        const auto after = grid.ReadLocalValue(controls::Grid::CornerRadiusProperty());
        if (winrt::get_abi(after) == winrt::get_abi(original_local)) return true;
        if (auto first = original_local.try_as<winrt::Windows::Foundation::IPropertyValue>()) {
            if (after.try_as<winrt::Windows::Foundation::IPropertyValue>()) {
                return same(winrt::unbox_value<wux::CornerRadius>(original_local),winrt::unbox_value<wux::CornerRadius>(after));
            }
        }
        return false;
    }
    void stop_readiness() noexcept {
        try{if(readiness_timer){readiness_timer.Stop();if(readiness_tick.value)readiness_timer.Tick(readiness_tick);}}catch(...){}
        readiness_tick={};readiness_timer=nullptr;candidates.clear();
    }
    void refresh_panels(){
        auto bars=islands::taskbars();
        std::erase_if(bars,[](HWND bar){return GetWindowThreadProcessId(bar,nullptr)!=GetCurrentThreadId();});
        bool panels_changed=false;
        std::erase_if(panels,[&](auto& panel){
            const auto match=std::find(bars.begin(),bars.end(),panel.window);
            if(match!=bars.end() && panel.root.XamlRoot()){bars.erase(match);return false;}
            if(panel.item)panel.item->close();
            panels_changed=true;return true;
        });
        for(const auto& weak:candidates)if(const auto next=weak.get()){
            if(bars.empty())break;
            if(!islands::resolve_taskbar_tree(next).ready())continue;
            if(std::any_of(panels.begin(),panels.end(),[&](const auto& panel){return panel.root.XamlRoot()==next.XamlRoot();}))continue;
            if(const auto bar=match_bar(next,bars)){panels.push_back({bar,next,{}});panels_changed=true;}
        }
        if(panels_changed && media)configure_views(panel_settings);
        if(bars.empty() || std::chrono::steady_clock::now()-readiness_started>=std::chrono::seconds(8))stop_readiness();
    }
    void check_readiness() noexcept {
        if(stopping)return;
        if(discovery_finished){
            try{refresh_panels();}catch(...){stop_readiness();}
            return;
        }
        try{
            ++readiness_checks;
            std::vector<wux::FrameworkElement> ready;
            for(const auto& weak:candidates)if(const auto candidate=weak.get()){
                const auto tree=islands::resolve_taskbar_tree(candidate);
                if(tree.ready()){
                    if(std::none_of(ready.begin(),ready.end(),[&](const auto& current){return current.XamlRoot()==candidate.XamlRoot();}))
                        ready.push_back(candidate);
                }else missing_part=tree.missing();
            }
            if(!ready.empty()){
                auto bars=islands::taskbars();
                std::erase_if(bars,[](HWND bar){return GetWindowThreadProcessId(bar,nullptr)!=GetCurrentThreadId();});
                const auto elapsed=std::chrono::steady_clock::now()-readiness_started;
                // The secondary frame can be ready first during logon.
                if(ready.size()<bars.size() && elapsed<std::chrono::seconds(5))return;
                std::vector<Panel> found;
                for(const auto& candidate:ready){
                    if(bars.empty())break;
                    if(const auto bar=match_bar(candidate,bars))found.push_back({bar,candidate,{}});
                }
                const auto main=std::find_if(found.begin(),found.end(),[](const auto& panel){
                    return (islands::monitor_info(panel.window).dwFlags&MONITORINFOF_PRIMARY)!=0;
                });
                if(main!=found.end() || (!found.empty() && !shared->settings.behavior.primary_only && elapsed>=std::chrono::seconds(5))){
                    frame=(main==found.end()?found.front():*main).root;
                    panels=std::move(found);
                    discovery_finished=true;stop_readiness();probe(islands::resolve_taskbar_tree(frame).grid);return;
                }
                missing_part=L"панель основного монитора";
            }
            if(std::chrono::steady_clock::now()-readiness_started>=std::chrono::seconds(8)){
                discovery_finished=true;stop_readiness();inspect_tree();
                const auto detail=L"Готовность панели: "+missing_part+L" недоступен после ожидания 8 с. Диагностика: native-tree.txt.";
                report(islands::Phase::failed,HRESULT_FROM_WIN32(ERROR_NOT_FOUND),detail.c_str());
            }
        }catch(...){discovery_finished=true;stop_readiness();report(islands::Phase::failed,winrt::to_hresult(),L"Не удалось проверить готовность XAML-дерева панели.");}
    }
    void consider_frame(wux::FrameworkElement candidate) {
        DWORD expected=0;const auto thread=GetCurrentThreadId();
        if(!discovery_thread.compare_exchange_strong(expected,thread) && expected!=thread)return;
        if(stopping || (discovery_finished && !shared->probe_passed))return;
        for(const auto& panel:panels)if(panel.root==candidate)return;
        for(const auto& weak:candidates)if(weak.get()==candidate)return;
        if(!frame)frame=candidate;
        candidates.push_back(winrt::make_weak(candidate));
        if(const auto control=candidate.try_as<controls::Control>())control.ApplyTemplate();
        if(!readiness_timer){
            readiness_started=std::chrono::steady_clock::now();readiness_timer=wux::DispatcherTimer{};readiness_timer.Interval(std::chrono::milliseconds(50));
            const auto weak=weak_from_this();readiness_tick=readiness_timer.Tick([weak](auto&&,auto&&){if(auto self=weak.lock())self->check_readiness();});
            if(!discovery_finished)report(islands::Phase::attached,S_OK,L"TaskbarFrame найден. Ожидание RootGrid, списка приложений и системного трея…");
            readiness_timer.Start();
        }
        check_readiness();
    }
    void dump_tree(wux::DependencyObject node,std::wofstream& output,wux::UIElement root,unsigned depth=0) {
        if(depth>30)return;
        for(unsigned index=0;index<depth;++index)output<<L"  ";
        output<<winrt::get_class_name(node).c_str();
        if(auto element=node.try_as<wux::FrameworkElement>()) {
            output<<L" name="<<element.Name().c_str()<<L" size="<<element.ActualWidth()<<L"x"<<element.ActualHeight();
            try {const auto point=element.TransformToVisual(root).TransformPoint({0,0});output<<L" at="<<point.X<<L","<<point.Y;}catch(...){}
            try{
                const auto offset=element.ActualOffset();output<<L" layout="<<offset.x<<L","<<offset.y<<L" opacity="<<element.Opacity();
                if(const auto transitions=element.Transitions())for(const auto& transition:transitions)output<<L" transition="<<winrt::get_class_name(transition).c_str();
                if(const auto panel=element.try_as<controls::Panel>())if(const auto transitions=panel.ChildrenTransitions())for(const auto& transition:transitions)output<<L" child_transition="<<winrt::get_class_name(transition).c_str();
                const auto visual=wux::Hosting::ElementCompositionPreview::GetElementVisual(element);
                if(!visual)throw winrt::hresult_error(RO_E_CLOSED);
                output<<L" visual="<<visual.Offset().x<<L","<<visual.Offset().y<<L" scale="<<visual.Scale().x<<L","<<visual.Scale().y<<L" visual_opacity="<<visual.Opacity();
                if(const auto clip=visual.Clip())output<<L" clip="<<winrt::get_class_name(clip).c_str();
                if(const auto implicit=islands::animation_object(visual).ImplicitAnimations())for(const auto& item:implicit)output<<L" implicit="<<item.Key().c_str();
            }catch(...){}
        }
        if(auto border=node.try_as<controls::Border>()){
            const auto radius=border.CornerRadius();const auto stroke=border.BorderThickness();
            output<<L" radius="<<radius.TopLeft<<L","<<radius.TopRight<<L","<<radius.BottomRight<<L","<<radius.BottomLeft<<L" stroke="<<stroke.Left<<L","<<stroke.Top<<L","<<stroke.Right<<L","<<stroke.Bottom;
            if(border.Background())output<<L" backgroundOpacity="<<border.Background().Opacity();
        }
        output<<L"\n";
        const auto count=wux::Media::VisualTreeHelper::GetChildrenCount(node);
        for(int index=0;index<count;++index)dump_tree(wux::Media::VisualTreeHelper::GetChild(node,index),output,root,depth+1);
    }
    void inspect_tree() noexcept {
        try {
            HMODULE module=nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&DllCanUnloadNow),&module);
            wchar_t path[32768]{};GetModuleFileNameW(module,path,ARRAYSIZE(path));
            std::wofstream output(std::filesystem::path(path).parent_path()/L"native-tree.txt");
            wux::UIElement root=frame;
            if(frame && frame.XamlRoot() && frame.XamlRoot().Content())root=frame.XamlRoot().Content();
            if(!root)return;
            dump_tree(root,output,root);
            output<<L"dock displays="<<extended_displays.load()<<L"\n";
            output<<L"discovery checks="<<readiness_checks<<L" missing="<<missing_part<<L" composition_diag_disabled_reads="<<islands::element_diagnostics::reads.load()<<L" registry_imports_restored="<<islands::element_diagnostics::imports_restored.load()<<L"\n";
            for(const auto& panel:panels){
                const auto mi=islands::monitor_info(panel.window);
                output<<mi.szDevice<<L" primary="<<((mi.dwFlags&MONITORINFOF_PRIMARY)!=0)
                    <<L" dpi="<<GetDpiForWindow(panel.window)<<L" scale="<<panel.root.XamlRoot().RasterizationScale()
                    <<L" enabled="<<static_cast<bool>(panel.item)<<L" player="<<(panel.item && panel.item==view)
                    <<L" profile="<<islands::monitor_profile(shared->settings,mi.szDevice)<<L"\n";
                if(panel.item)output<<panel.item->describe()<<L"\n";
            }
        }catch(...){}
    }
    void finish_probe() {
        timer.Stop();
        if(tick_token.value){timer.Tick(tick_token);tick_token={};}
        storyboard.Stop();
        const bool value_restored=same(grid.CornerRadius(),original_effective) && local_unchanged();
        if(!islands::element_diagnostics::imports_restored) {
            report(islands::Phase::failed,HRESULT_FROM_WIN32(ERROR_WRITE_FAULT),L"Не удалось восстановить временные импорты диагностики XAML. Сеанс остановлен.");
        }else if(value_restored && applied_checked) {
            InterlockedExchange(&shared->probe_passed,1);
            report(islands::Phase::verified,S_OK,L"PASS: taskbar CornerRadius changed through an animation and restored; original local value/binding preserved.");
        } else report(islands::Phase::failed,E_FAIL,L"FAIL: the radius override or exact restoration could not be verified.");
    }
    void probe(controls::Grid ready_grid) try {
        if(stopping || !frame || storyboard) return;
        grid=ready_grid;missing_part=L"none";
        inspect_tree();
        original_local=grid.ReadLocalValue(controls::Grid::CornerRadiusProperty());
        original_effective=grid.CornerRadius();
        storyboard=animation::Storyboard{};
        animation::ObjectAnimationUsingKeyFrames override_radius;
        animation::DiscreteObjectKeyFrame key;
        const double test_radius=original_effective.TopLeft==12?13:12;
        key.KeyTime(animation::KeyTimeHelper::FromTimeSpan(TimeSpan{0}));
        key.Value(winrt::box_value(wux::CornerRadius{test_radius,test_radius,test_radius,test_radius}));
        override_radius.KeyFrames().Append(key);
        override_radius.Duration(wux::DurationHelper::Forever());
        animation::Storyboard::SetTarget(override_radius,grid);
        animation::Storyboard::SetTargetProperty(override_radius,L"CornerRadius");
        storyboard.Children().Append(override_radius);
        storyboard.Begin();
        report(islands::Phase::probing,S_OK,L"Native taskbar root found. Testing reversible CornerRadius override.");
        timer=wux::DispatcherTimer{};
        timer.Interval(std::chrono::milliseconds(200));
        const std::weak_ptr<Runtime> weak=shared_from_this();
        tick_token=timer.Tick([weak,test_radius](auto&&,auto&&) {
            if(auto self=weak.lock()) try {
                if(!self->applied_checked) {
                    self->applied_checked=same(self->grid.CornerRadius(),wux::CornerRadius{test_radius,test_radius,test_radius,test_radius}) && self->local_unchanged();
                    if(!self->applied_checked) { self->finish_probe(); return; }
                    self->storyboard.Stop();
                } else self->finish_probe();
            } catch(...) { self->restore(); self->report(islands::Phase::failed,winrt::to_hresult(),L"XAML rejected the reversible property test."); }
        });
        timer.Start();
    } catch(...) { restore(); report(islands::Phase::failed,winrt::to_hresult(),L"Unable to create the reversible CornerRadius override."); }

    void restore() noexcept {
        dock_targets({});
        stop_readiness();
        if(media){media->close();media.reset();}
        for(auto& panel:panels)if(panel.item){panel.item->close();panel.item.reset();}
        panel_commands={};view.reset();
        try { if(timer){timer.Stop();if(tick_token.value)timer.Tick(tick_token);} if(storyboard)storyboard.Stop(); } catch(...) {}
        tick_token={};
    }
    void configure_views(islands::Settings settings) {
        settings=islands::normalize(settings);panel_settings=settings;
        std::vector<islands::MonitorTarget> targets;
        for(const auto& panel:panels){
            const auto mi=islands::monitor_info(panel.window);
            targets.push_back({mi.szDevice,(mi.dwFlags&MONITORINFOF_PRIMARY)!=0});
        }
        const auto player=islands::player_monitor(settings,targets);
        islands::dock::Bars dock{};
        std::size_t dock_count=0;
        view.reset();
        for(std::size_t i=0;i<panels.size();++i){
            auto& panel=panels[i];
            const auto& target=targets[i];
            const bool enabled=islands::monitor_enabled(settings,target.device.c_str(),target.primary);
            const bool selected=player==static_cast<int>(i);
            if(!enabled){
                if(panel.item){panel.item->close();panel.item.reset();}
                continue;
            }
            const auto appearance=islands::appearance(settings,target.device.c_str());
            if(!panel.item){
                // Closing one display must not cancel the media service or other displays' artwork.
                const auto group=std::make_shared<islands::AsyncTasks>();tasks.push_back(group);
                auto commands=panel_commands;commands.taskbar=panel.window;
                panel.item=std::make_shared<islands::IslandsView>(panel.root,appearance,group,commands,[weak=weak_from_this()](HRESULT error){
                    if(auto self=weak.lock()){self->restore();self->report(islands::Phase::failed,error,L"Taskbar layout update failed. Original taskbar restored.");}
                });
                panel.item->player_screen(selected);
                panel.item->start();
                if(media)panel.item->media(media->snapshot());
            }else{
                panel.item->player_screen(selected);
                panel.item->apply(appearance);
            }
            if(selected)view=panel.item;
            if(islands::dock::requested(appearance) && dock_count<dock.size())dock[dock_count++]=panel.window;
        }
        dock_targets(dock);
        std::erase_if(tasks,[](const auto& group){return group.use_count()==1 && WaitForSingleObject(group->drained(),0)==WAIT_OBJECT_0;});
        if(media)media->prefer(settings.preferred);
    }
    static HWND match_bar(wux::FrameworkElement candidate,std::vector<HWND>& bars) {
        auto selected=bars.end();
        const auto root=candidate.XamlRoot();
        auto best=std::numeric_limits<double>::max();
        HMONITOR peer_monitor=nullptr;
        try{
            if(auto peer=wux::Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(candidate)){
                const auto box=peer.GetBoundingRectangle();
                if(box.Width>0 && box.Height>0)peer_monitor=MonitorFromPoint({static_cast<LONG>(box.X+box.Width/2),static_cast<LONG>(box.Y+box.Height/2)},MONITOR_DEFAULTTONULL);
            }
        }catch(...){}
        for(auto it=bars.begin();it!=bars.end();++it){
            RECT r{};if(!GetWindowRect(*it,&r))continue;
            const auto score=islands::taskbar_match_cost(root.Size().Width,root.Size().Height,root.RasterizationScale(),
                GetDpiForWindow(*it),r.right-r.left,r.bottom-r.top,
                peer_monitor && peer_monitor==MonitorFromWindow(*it,MONITOR_DEFAULTTONULL));
            if(score<best){best=score;selected=it;}
        }
        if(selected==bars.end())return nullptr;
        const auto bar=*selected;bars.erase(selected);return bar;
    }
    void enable_ui(islands::Settings settings) {
        if(!shared->probe_passed)winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_NOT_READY));
        if(media){configure_views(settings);return;}
        std::erase_if(tasks,[](const auto& group){return WaitForSingleObject(group->drained(),0)==WAIT_OBJECT_0;});
        const auto group=std::make_shared<islands::AsyncTasks>();tasks.push_back(group);
        const auto weak=weak_from_this();
        islands::MediaCommands commands;
        commands.settings_process=shared->controller_pid;commands.shared=shared;
        commands.action=[weak](islands::MediaAction action){if(auto self=weak.lock();self && self->media)self->media->act(action);};
        commands.seek=[weak](std::int64_t position,std::uint64_t revision){if(auto self=weak.lock();self && self->media)self->media->seek(position,revision);};
        commands.select_source=[weak](std::uint64_t id){if(auto self=weak.lock();self && self->media)self->media->select_source(id);};
        commands.browse_sources=[weak](bool open){if(auto self=weak.lock();self && self->media)self->media->browse_sources(open);};
        commands.open_source=[weak]{
            if(auto self=weak.lock();self && self->shared){
                const auto controller=self->shared->controller_pid;
                if(controller && controller!=ASFW_ANY)AllowSetForegroundWindow(controller);
                InterlockedExchange(&self->shared->open_source,1);
                SetEvent(self->changed.get());
            }
        };
        commands.visualizer_request=[weak](bool enabled){if(auto self=weak.lock()){InterlockedExchange(&self->shared->visualizer_requested,enabled?1:0);SetEvent(self->changed.get());}};
        commands.audio_level=[weak]{if(auto self=weak.lock()){
            const auto age=GetTickCount()-static_cast<DWORD>(self->shared->audio_tick);
            if(age<250)return std::clamp(static_cast<float>(self->shared->audio_level)/65535.f,0.f,1.f);
        }return 0.f;};
        if(panels.empty())winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
        panel_commands=commands;
        configure_views(settings);
        media=std::make_shared<islands::MediaService>(frame.Dispatcher(),group,[weak](islands::MediaSnapshot snapshot){if(auto self=weak.lock();self && self->media){
            std::wstring sources;
            for(const auto& source:snapshot.sources){auto title=source.title;for(auto& character:title)if(character==L'\t' || character==L'\r' || character==L'\n')character=L' ';sources+=std::to_wstring(source.id)+L"\t"+source.app_id+L"\t"+title+L"\n";}
            InterlockedIncrement(&self->shared->media_sequence);self->shared->media_revision=snapshot.media_revision;self->shared->active_source=snapshot.active_source;
            const auto ratio=snapshot.timeline.ratio(snapshot.timeline.current());
            InterlockedExchange(&self->shared->progress,snapshot.available && snapshot.timeline.known_duration()?static_cast<LONG>(ratio*1000):-1);
            self->shared->current_app[0]=0;
            for(const auto& source:snapshot.sources)if(source.id==snapshot.active_source)wcsncpy_s(self->shared->current_app,source.app_id.c_str(),_TRUNCATE);
            wcsncpy_s(self->shared->current_title,snapshot.title.c_str(),_TRUNCATE);
            wcsncpy_s(self->shared->current_artist,snapshot.artist.c_str(),_TRUNCATE);
            wcsncpy_s(self->shared->media_sources,sources.c_str(),_TRUNCATE);MemoryBarrier();InterlockedIncrement(&self->shared->media_sequence);
            for(const auto& panel:self->panels)if(panel.item)panel.item->media(snapshot);
        }});
        media->prefer(settings.preferred);media->start();
        report(islands::Phase::active,S_OK,L"Native taskbar islands enabled. The media island follows the system's current media session.");
    }
    void execute(islands::Command requested,islands::Settings settings,LONG sequence,islands::MediaRequest media_request={}) noexcept {
        try {
            if(requested==islands::Command::enable)enable_ui(settings);
            else if(requested==islands::Command::disable){restore();report(islands::Phase::disabled,S_OK,L"The native taskbar is restored. Settings remain available.");}
            else if(requested==islands::Command::apply){if(media)configure_views(settings);}
            else if(requested==islands::Command::inspect)inspect_tree();
            else if(requested==islands::Command::sleep_timer && media){
                const auto weak=weak_from_this();
                media->schedule(static_cast<unsigned>(std::clamp<std::int64_t>(media_request.position,0,60)),[weak]{
                    if(auto self=weak.lock())InterlockedExchange(&self->shared->pause_completed,1);
                });
            }
            else if(requested==islands::Command::expand_media){if(view)view->expand_player();}
            else if(requested==islands::Command::preview_media){if(view)view->expand_player(true);}
            else if(requested==islands::Command::select_media_source){if(media)media->select_source(media_request.source);}
            else if(requested==islands::Command::seek_media){if(media)media->seek_elapsed(media_request.position,media_request.revision,media_request.source);}
        }catch(const winrt::hresult_error& error){const auto detail=L"XAML / структура панели: "+std::wstring(error.message())+L" Изменения сняты.";restore();report(islands::Phase::failed,error.code(),detail.c_str());}
        catch(...){const auto error=winrt::to_hresult();restore();report(islands::Phase::failed,error,L"Native taskbar structure or a requested XAML override is incompatible. All own elements were removed.");}
        InterlockedExchange(&shared->acknowledgement,sequence);SetEvent(changed.get());
    }
    void stop_ui() noexcept {
        restore();
        for(const auto& group:tasks)group->close();
        panels.clear();frame=nullptr;grid=nullptr;timer=nullptr;storyboard=nullptr;original_local=nullptr;
        winrt::clear_factory_cache();
        SetEvent(restored.get());
    }
    HRESULT detach_tree() noexcept {
        if(registration && WaitForSingleObject(registration.get(),5000)!=WAIT_OBJECT_0)return HRESULT_FROM_WIN32(WAIT_TIMEOUT);
        if(service && callback) {
            // Advise can retain the callback before returning a failure.
            const auto result=service->UnadviseVisualTreeChange(callback.get());
            if(FAILED(result))return result;
        }
        callback=nullptr;return S_OK;
    }
    bool drain_async() noexcept {
        const auto deadline=GetTickCount64()+5000;
        for(const auto& group:tasks){
            const auto now=GetTickCount64();
            if(WaitForSingleObject(group->drained(),now<deadline?static_cast<DWORD>(deadline-now):0)!=WAIT_OBJECT_0)return false;
        }
        tasks.clear();return true;
    }
    void write_cleanup(HRESULT result) noexcept {
        try {
            HMODULE module=nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&DllCanUnloadNow),&module);
            wchar_t path[32768]{};GetModuleFileNameW(module,path,ARRAYSIZE(path));
            std::wofstream output(std::filesystem::path(path).parent_path()/L"last-exit.txt");
            output<<L"cleanup_hresult="<<static_cast<unsigned long>(result)<<L"\nui_restored="<<(WaitForSingleObject(restored.get(),0)==WAIT_OBJECT_0)
                <<L"\ntree_unsubscribed="<<(!callback)<<L"\nasync_groups="<<tasks.size()
                <<L"\nmodule_locks="<<static_cast<std::uint32_t>(winrt::get_module_lock())<<L"\n";
            Handle snapshot{CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId())};
            MODULEENTRY32W item{sizeof(item)};
            if(snapshot && Module32FirstW(snapshot.get(),&item))do{
                if(_wcsicmp(item.szModule,L"Stillbar.Core.dll"))continue;
                const auto can_unload=reinterpret_cast<HRESULT(WINAPI*)()>(GetProcAddress(item.hModule,"DllCanUnloadNow"));
                output<<L"resident="<<item.szExePath<<L" can_unload="<<(can_unload?can_unload():E_NOINTERFACE)<<L"\n";
            }while(Module32NextW(snapshot.get(),&item));
        }catch(...){}
    }
    void dispatch_stop() noexcept {
        if(stopping.exchange(true))return;
        try {
            if(frame) {
                const auto self=shared_from_this();
                frame.Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal,[self]{self->stop_ui();});
            } else stop_ui();
        } catch(...) { report(islands::Phase::failed,winrt::to_hresult(),L"Unable to dispatch cleanup onto the taskbar UI thread."); }
    }
    static HRESULT run_owner_loop(void* context) {
        const auto apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        std::unique_ptr<WaitContext> held{static_cast<WaitContext*>(context)};
        const auto self=held->runtime;
        // Keep the single observer until shutdown. A newly plugged-in monitor
        // gets a new TaskbarFrame without a second connection to Explorer.
        // Work area changes must never block the taskbar's XAML dispatcher.
        // This worker already observes the controller exiting, even on a crash.
        islands::dock::Layout dock;
        DWORD recheck=INFINITE;
        HANDLE handles[]{self->owner.get(),self->command.get(),self->dock_changed.get()};
        for(;;){
            const auto wait=WaitForMultipleObjects(self->dock_changed?3:2,handles,FALSE,recheck);
            if(wait==WAIT_OBJECT_0+2 || wait==WAIT_TIMEOUT){
                islands::dock::Bars targets;
                {std::lock_guard lock(self->dock_mutex);targets=self->dock_bars;}
                const auto previous=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
                self->extended_displays=dock.update(targets);
                if(previous)SetThreadDpiAwarenessContext(previous);
                recheck=targets.front() || self->extended_displays.load()?900:INFINITE;
                continue;
            }
            if(wait==WAIT_OBJECT_0)break;
            if(wait!=WAIT_OBJECT_0+1)break;
            const auto requested=static_cast<islands::Command>(self->shared->command);
            if(requested==islands::Command::stop)break;
            const auto sequence=self->shared->request;const auto settings=self->shared->settings;const auto media_request=self->shared->media_request;
            try{if(self->frame)self->frame.Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal,[self,requested,settings,sequence,media_request]{if(!self->stopping)self->execute(requested,settings,sequence,media_request);});}catch(...){self->report(islands::Phase::failed,winrt::to_hresult(),L"Unable to dispatch the requested change onto the taskbar UI thread.");}
        }
        const auto previous=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        dock.reset();
        if(previous)SetThreadDpiAwarenessContext(previous);
        self->dispatch_stop();
        const auto detached=self->detach_tree();
        HRESULT result=detached;
        if(WaitForSingleObject(self->restored.get(),5000)!=WAIT_OBJECT_0 || !self->drain_async())result=HRESULT_FROM_WIN32(WAIT_TIMEOUT);
        if(SUCCEEDED(result)) {
            self->callback=nullptr;self->service=nullptr;self->diagnostics=nullptr;
            winrt::clear_factory_cache();
            self->registration.reset();
            self->write_cleanup(result);
            InterlockedExchange(&self->shared->acknowledgement,self->shared->request);
            InterlockedExchange(&self->shared->cleanup_complete,1);
            self->report(islands::Phase::disabled,S_OK,L"UI restored, callbacks revoked, asynchronous work drained. The worker is preparing to unload the module.");
            std::lock_guard lock(runtime_mutex);
            if(runtime==self)runtime.reset();
        }else{self->write_cleanup(result);self->report(islands::Phase::failed,result,L"Cleanup did not complete within the deadline. A full Explorer restart is required.");}
        if(SUCCEEDED(apartment))CoUninitialize();
        return result;
    }
    static DWORD WINAPI wait_for_owner(void* context) {
        const auto module=static_cast<WaitContext*>(context)->module;
        const auto result=run_owner_loop(context);
        const bool idle=SUCCEEDED(result) && winrt::get_module_lock().wait_idle(5000);
        if(idle){
            // A final COM Release can still be returning when its object counter reaches zero.
            Sleep(200);
            if(!winrt::get_module_lock())FreeLibrary(module);
        }
        FreeLibraryAndExitThread(module,SUCCEEDED(result)?0:static_cast<DWORD>(result));
    }
    void start_waiter() {
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&wait_for_owner),&module)){
            report(islands::Phase::failed,HRESULT_FROM_WIN32(GetLastError()),L"Unable to acquire the cleanup thread's module reference.");return;
        }
        auto held=new WaitContext{shared_from_this(),module};
        DWORD id=0;
        Handle thread{CreateThread(nullptr,0,wait_for_owner,held,0,&id)};
        if(!thread) {const auto error=GetLastError();delete held;FreeLibrary(module);report(islands::Phase::failed,HRESULT_FROM_WIN32(error),L"Unable to start the controller-lifetime cleanup watcher.");}
        else InterlockedExchange(&shared->worker_thread_id,static_cast<LONG>(id));
    }
    static DWORD WINAPI register_callback(void* context) {
        std::unique_ptr<std::shared_ptr<Runtime>> held{static_cast<std::shared_ptr<Runtime>*>(context)};
        const auto self=*held;
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            const auto result=islands::element_diagnostics::advise(self->service.get(),self->callback.get());
            if(FAILED(result))self->report(islands::Phase::failed,result,result==E_UNEXPECTED?L"Служба XAML Windows отклонила подключение к панели. Для восстановления диагностики перезапустите Проводник и включите панель повторно.":L"Не удалось подписаться на структуру XAML панели: IVisualTreeService::AdviseVisualTreeChange.");
            winrt::uninit_apartment();
        } catch(...) { self->report(islands::Phase::failed,winrt::to_hresult(),L"Unable to register the visual-tree callback."); }
        return 0;
    }
    HRESULT start_registration() {
        auto held=new std::shared_ptr<Runtime>(shared_from_this());
        registration.reset(CreateThread(nullptr,0,register_callback,held,0,nullptr));
        if(!registration){delete held;return HRESULT_FROM_WIN32(GetLastError());}
        return S_OK;
    }
};

struct Watcher : winrt::implements<Watcher,IVisualTreeServiceCallback2,winrt::non_agile> {
    std::weak_ptr<Runtime> owner;
    explicit Watcher(std::shared_ptr<Runtime> value):owner(value){}
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation,VisualElement element,VisualMutationType mutation) noexcept override {
        if(mutation!=Add || !element.Type || wcscmp(element.Type,L"Taskbar.TaskbarFrame"))return S_OK;
        const auto self=owner.lock();
        if(!self || self->stopping)return S_OK;
        InterlockedIncrement(&self->shared->elements_seen);
        try {
            winrt::com_ptr<IInspectable> object;
            const auto resolved=self->diagnostics->GetIInspectableFromHandle(element.Handle,reinterpret_cast<::IInspectable**>(object.put_void()));
            if(FAILED(resolved))return S_OK;
            if(winrt::get_class_name(object.as<winrt::Windows::Foundation::IInspectable>())!=L"Taskbar.TaskbarFrame")return S_OK;
            InterlockedIncrement(&self->shared->frames_seen);
            const auto candidate=object.as<wux::FrameworkElement>();const auto weak_frame=winrt::make_weak(candidate);const auto weak=std::weak_ptr<Runtime>{self};
            candidate.Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low,[weak,weak_frame]{if(auto held=weak.lock();held && !held->stopping)try{if(auto element=weak_frame.get())held->consider_frame(element);}catch(...){held->report(islands::Phase::failed,winrt::to_hresult(),L"Не удалось применить шаблон панели перед проверкой готовности.");}});
        } catch(...) { self->report(islands::Phase::failed,winrt::to_hresult(),L"The taskbar root is incompatible with Windows.UI.Xaml."); }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle,VisualElementState,LPCWSTR) noexcept override { return S_OK; }
};

struct Provider : winrt::implements<Provider,IObjectWithSite,winrt::non_agile> {
    std::weak_ptr<Runtime> active;
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* value) noexcept override {
        try {
            if(!value) { if(auto self=active.lock())self->dispatch_stop();active.reset();return S_OK; }
            std::lock_guard lock(runtime_mutex);
            if(runtime && !runtime->stopping)return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
            auto context=std::make_shared<Runtime>();
            if(!context->connect())return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            winrt::com_ptr<IUnknown> site;site.copy_from(value);
            context->diagnostics=site.as<IXamlDiagnostics>();context->service=site.as<IVisualTreeService>();
            context->callback=winrt::make_self<Watcher>(context).as<IVisualTreeServiceCallback2>();
            runtime=context;active=context;
            context->report(islands::Phase::attached,S_OK,L"Own XAML diagnostics provider attached to Explorer; waiting for the native taskbar root.");
            const auto registered=context->start_registration();
            if(FAILED(registered))return registered;
            context->start_waiter();return S_OK;
        } catch(...) { const auto error=winrt::to_hresult(); if(runtime)runtime->report(islands::Phase::failed,error,L"Unable to initialize our XAML diagnostics provider.");return error; }
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID iid,void** result) noexcept override {
        if(!result)return E_POINTER;*result=nullptr;
        if(auto self=active.lock();self && self->diagnostics)return self->diagnostics->QueryInterface(iid,result);
        return E_FAIL;
    }
};
struct Factory : winrt::implements<Factory,IClassFactory,winrt::non_agile> {
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** result) noexcept override {
        if(outer)return CLASS_E_NOAGGREGATION;
        try{return winrt::make<Provider>().as(iid,result);}catch(...){return winrt::to_hresult();}
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override { return S_OK; }
};
}

STDAPI DllGetClassObject(REFCLSID id,REFIID iid,void** result) {
    if(id!=islands::provider_id)return CLASS_E_CLASSNOTAVAILABLE;
    try{return winrt::make<Factory>().as(iid,result);}catch(...){return winrt::to_hresult();}
}
STDAPI DllCanUnloadNow() { return winrt::get_module_lock()?S_FALSE:S_OK; }
