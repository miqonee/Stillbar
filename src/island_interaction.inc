    // All of these objects belong to this XamlRoot's dispatcher.
    using Color=winrt::Windows::UI::Color;
    using Brush=xaml::Media::SolidColorBrush;
    std::array<motion::Group,3> groups_;
    std::array<ui::Border,3> strips_,fills_,shadows_;
    ui::Canvas hints_,tray_badges_;
    motion::ClockPeek peek_;
    ui::Border notice_,clock_badge_;
    ui::TextBlock notice_text_,clock_text_;
    motion::Hint notice_fade_;
    motion::TrayMotion tray_motion_;
    std::array<motion::Hint,3> indicator_fades_;
    struct BatteryBadge {
        ui::Border box;
        ui::TextBlock icon,label;
        motion::Hint fade;
        motion::DeviceMotion motion;
        double height=0;
        peripherals::Level level;
    };
    std::array<BatteryBadge,peripherals::Levels{}.size()> batteries_;
    motion::PlayerWidth player_width_;
    motion::MiniHover mini_hover_;
    motion::Bounds battery_space_,clock_space_,notice_space_,widget_bounds_;
    motion::TaskbarRegion region_;
    std::uint64_t next_clock_=0,restore_apps_at_=0,dismissed_layout_=0;
    xaml::Shapes::Ellipse ring_;
    xaml::DispatcherTimer pulse_{nullptr};
    winrt::event_token pulse_tick_{},wheel_token_{},clock_tap_{};
    struct Zoom {
        motion::Layer layer;
        xaml::FrameworkElement owner{nullptr};
        double scale=1.;
        std::uint64_t release_at=0;
    };
    std::vector<Zoom> zooms_;
    HWND bar_=nullptr,last_window_=nullptr;
    bool allow_player_=true,mini_=false,maximized_=false,can_animate_=false;
    bool player_present_=false,decorated_=false,started_=false;
    std::uint64_t announce_until_=0,force_until_=0,last_sample_=0;
    LiveState live_{};
    double available_height_=0;
    std::wstring last_title_;
    std::wstring effect_state()const{
        unsigned lit=0,shadow=0;HRESULT error=S_OK;
        for(auto surface:{media_surface_.get(),app_surface_.get(),tray_surface_.get()})if(surface){
            if(surface->effects().lit())++lit;
            if(FAILED(surface->effects().error()))error=surface->effects().error();
        }
        for(const auto& host:shadows_)if(host.Visibility()==xaml::Visibility::Visible)++shadow;
        return L" glints="+std::to_wstring(lit)+L" shadows="+std::to_wstring(shadow)+
            L" zooms="+std::to_wstring(zooms_.size())+L" effects_error="+std::to_wstring(static_cast<unsigned>(error))+
            L" apps_open="+std::to_wstring(groups_[1].target.value_or(true))+L" maximized="+std::to_wstring(maximized_)+
            L" tray_open="+std::to_wstring(groups_[2].target.value_or(true))+L" clock_peek="+std::to_wstring(peek_.gate.visible)+
            L" player_open="+std::to_wstring(player_present_ && groups_[0].target.value_or(true))+
            L" input_region="+std::to_wstring(region_.active());
    }

    static bool custom_dark(const Settings& s,bool system){
        return theme_dark(s.behavior.theme,s.night!=0,system);
    }
    static Color mix(Color base,Color accent,unsigned weight){
        const auto blend=[&](BYTE a,BYTE b){return static_cast<BYTE>((a*(100-weight)+b*weight)/100);};
        return {255,blend(base.R,accent.R),blend(base.G,accent.G),blend(base.B,accent.B)};
    }
    static Color rgb(COLORREF value){return {255,GetRValue(value),GetGValue(value),GetBValue(value)};}
    static void paint_border(const ui::Border& border,Color color){
        auto fill=border.Background().try_as<Brush>();
        if(!fill || fill.Color()!=color)border.Background(Brush{color});
    }
    static void visible(const xaml::UIElement& item,bool show){
        const auto value=show?xaml::Visibility::Visible:xaml::Visibility::Collapsed;
        if(item.Visibility()!=value)item.Visibility(value);
    }
    static void round_border(const ui::Border& item,double radius){
        if(item.CornerRadius().TopLeft!=radius)item.CornerRadius({radius,radius,radius,radius});
    }
    void create_hints(){
        ui::Grid::SetColumnSpan(hints_,128);ui::Grid::SetRowSpan(hints_,128);ui::Canvas::SetZIndex(hints_,600);
        hints_.IsHitTestVisible(false);panel_.Children().Append(hints_);
        const ui::Canvas parents[]{player_hit_area_,apps_layer_,tray_layer_};
        for(unsigned i=0;i<3;++i){
            auto shadow=shadows_[i];shadow.IsHitTestVisible(false);visible(shadow,false);
            parents[i].Children().InsertAt(0,shadow);
            strips_[i].Child(fills_[i]);fills_[i].HorizontalAlignment(xaml::HorizontalAlignment::Left);
            strips_[i].IsHitTestVisible(false);visible(strips_[i],false);hints_.Children().Append(strips_[i]);
        }
        ring_.Width(34);ring_.Height(34);ring_.StrokeThickness(2);
        ring_.StrokeDashArray(xaml::Media::DoubleCollection{});ring_.StrokeDashArray().Append(0);ring_.StrokeDashArray().Append(60);
        ring_.StrokeStartLineCap(xaml::Media::PenLineCap::Round);
        ring_.StrokeEndLineCap(xaml::Media::PenLineCap::Round);
        xaml::Media::RotateTransform rotate;rotate.Angle(-90);rotate.CenterX(17);rotate.CenterY(17);ring_.RenderTransform(rotate);
        ring_.IsHitTestVisible(false);visible(ring_,false);player_hit_area_.Children().Append(ring_);
        for(auto block:{notice_text_,clock_text_}){
            block.HorizontalAlignment(xaml::HorizontalAlignment::Center);block.VerticalAlignment(xaml::VerticalAlignment::Center);
            block.FontSize(13);block.TextTrimming(xaml::TextTrimming::CharacterEllipsis);block.Margin({8,0,8,0});
        }
        notice_.Child(notice_text_);notice_.Name(L"Stillbar.Notice");clock_badge_.Child(clock_text_);
        clock_badge_.Name(L"Stillbar.Clock");clock_text_.FontWeight({600});
        clock_text_.Margin({0});clock_text_.FontSize(14);
        notice_.IsHitTestVisible(false);visible(notice_,false);hints_.Children().Append(notice_);
        hints_.Children().Append(tray_badges_);
        clock_badge_.Background(Brush{Color{0,0,0,0}});
        clock_badge_.IsHitTestVisible(false);visible(clock_badge_,false);tray_badges_.Children().Append(clock_badge_);
        for(auto& item:batteries_){
            ui::StackPanel row;row.Orientation(ui::Orientation::Horizontal);row.Spacing(4);
            row.HorizontalAlignment(xaml::HorizontalAlignment::Center);row.VerticalAlignment(xaml::VerticalAlignment::Center);
            item.icon.FontFamily(xaml::Media::FontFamily{L"Segoe Fluent Icons"});item.icon.FontSize(14);
            item.icon.VerticalAlignment(xaml::VerticalAlignment::Center);
            item.label.FontSize(12.5);item.label.FontWeight({600});
            item.label.VerticalAlignment(xaml::VerticalAlignment::Center);
            row.Children().Append(item.icon);row.Children().Append(item.label);
            item.box.Child(row);item.box.IsHitTestVisible(false);item.box.Name(L"Stillbar.DeviceBattery");
            visible(item.box,false);tray_badges_.Children().Append(item.box);
        }
        const auto weak=weak_from_this();
        clock_tap_=clock_badge_.Tapped([weak](auto&&,const xaml::Input::TappedRoutedEventArgs& args){
            if(auto self=weak.lock();self && self->active_ && edge_clock(self->settings_.behavior) && self->peek_.gate.visible){
                args.Handled(true);self->peek_.tap();
            }
        });
        wheel_token_=player_hit_area_.PointerWheelChanged([weak](auto&&,const xaml::Input::PointerRoutedEventArgs& args){
            if(auto self=weak.lock();self && self->active_ && self->settings_.behavior.wheel && self->commands_.shared)try{
                const auto delta=args.GetCurrentPoint(self->player_hit_area_).Properties().MouseWheelDelta();
                if(delta){InterlockedExchangeAdd(&self->commands_.shared->wheel_delta,delta);args.Handled(true);}
            }catch(...){}
        });
        pulse_=xaml::DispatcherTimer{};
        pulse_tick_=pulse_.Tick([weak](auto&&,auto&&){
            if(auto self=weak.lock();self && self->active_)try{self->interact();}
            catch(...){const auto error=winrt::to_hresult();self->close();if(self->failed_)self->failed_(error);}
        });
    }
    void clear_zoom()noexcept{
        for(auto& zoom:zooms_)zoom.layer.clear();
        zooms_.clear();
    }
    void reset_interaction()noexcept{
        region_.restore();
        clear_zoom();
        for(auto surface:{media_surface_.get(),app_surface_.get(),tray_surface_.get()})
            if(surface)surface->highlight(false,0,false,0);
        if(tray_motion_.state() && tray_surface_)tray_surface_->reset();
        tray_motion_.clear(clock_badge_);
        for(auto& item:batteries_)item.motion.clear(item.box);
        for(auto& g:groups_)g.reset();
        try{
            for(unsigned i=0;i<3;++i){
                indicator_fades_[i].clear(strips_[i]);
            }
            visible(clock_badge_,false);notice_fade_.clear(notice_);visible(ring_,false);
            for(auto& item:batteries_)item.fade.clear(item.box);
            if(pulse_)pulse_.Stop();
        }catch(...){}
        decorated_=false;peek_={};mini_hover_={};next_clock_=restore_apps_at_=dismissed_layout_=0;player_width_={};
    }
    void close_interaction()noexcept{
        reset_interaction();
        try{
            if(pulse_)pulse_.Tick(pulse_tick_);
            if(player_hit_area_ && wheel_token_.value)player_hit_area_.PointerWheelChanged(wheel_token_);
            if(clock_badge_ && clock_tap_.value)clock_badge_.Tapped(clock_tap_);
            std::uint32_t index=0;if(panel_ && panel_.Children().IndexOf(hints_,index))panel_.Children().RemoveAt(index);
        }catch(...){}
        pulse_=nullptr;
    }
    void setup_interaction(){
        const auto& b=settings_.behavior;
        const bool islands=settings_.mode==AppearanceMode::islands;
        const bool compact=minimal_clock(b);
        hints_.IsHitTestVisible(islands && edge_clock(b));
        clock_badge_.IsHitTestVisible(false);
        if(islands && motion::needs_groups(b)){
            groups_[0].content.attach(player_canvas_);
            groups_[1].content.attach(repeater_);groups_[1].background.attach(apps_layer_);
            groups_[2].content.attach(tray_);groups_[2].background.attach(tray_layer_);
            if(slide_side(b,0))groups_[0].gate.visible=false;
            if(slide_side(b,2)){
                groups_[2].gate.visible=false;
                groups_[2].badges.attach(tray_badges_);
            }
            decorated_=true;
        }else if(compact){
            groups_[2].content.attach(tray_);
            decorated_=true;
        }
        if(compact){
            visible(clock_badge_,true);
            tray_motion_.attach(tray_,clock_badge_);
            groups_[2].gate.visible=false;
        }
        configure_pulse();
    }
    void configure_pulse(){
        const auto& b=settings_.behavior;
        const bool follows_mouse=motion::follows_pointer(b);
        if(follows_mouse || b.mini || b.lyrics || b.hide==edge || b.announce || b.adapt || b.devices || b.alerts || b.wheel){
            const bool fast=(follows_mouse || b.mini) && !(settings_.on_battery && b.saver);
            const auto period=std::chrono::milliseconds(fast?24:125);
            if(pulse_.Interval()!=period)pulse_.Interval(period);
            if(!pulse_.IsEnabled())pulse_.Start();
        }else pulse_.Stop();
    }
    void update_clock(std::uint64_t now) {
        if(now>=next_clock_){
            SYSTEMTIME time{};GetLocalTime(&time);
            wchar_t text[16]{};
            swprintf_s(text,L"%02u:%02u",static_cast<unsigned>(time.wHour),static_cast<unsigned>(time.wMinute));
            if(clock_text_.Text()!=text)clock_text_.Text(text);
            next_clock_=now+(60-time.wSecond)*1000-time.wMilliseconds;
        }
    }
    void update_devices(bool show,double height,bool dark,std::uint64_t now) {
        const auto& state=tray_motion_.state();
        const auto slot=state?clock_space_:battery_space_;
        const auto open_edge=state?groups_[2].bounds.x-10:slot.right();
        const auto count=show?peripherals::fit(live_.batteries,slot.width):0;
        for(std::size_t i=0;i<batteries_.size();++i){
            auto& item=batteries_[i];
            const bool render=i<count;
            if(state)visible(item.box,render);
            if(render){
                const auto level=live_.batteries[i];
                if(level!=item.level){
                    item.level=level;
                    item.icon.Text(peripherals::glyph(level.kind));
                    item.label.Text(std::to_wstring(level.percent)+L"%");
                    if(level.percent<=15)item.icon.Foreground(Brush{dark?Color{255,255,166,128}:Color{255,179,58,13}});
                    else item.icon.Foreground(item.label.Foreground());
                }
                const double cell=peripherals::badge_width;
                const auto track=motion::device_track(slot,open_edge,cell*static_cast<double>(i+1));
                if(!state || !item.motion.visual || track!=item.motion.track || height!=item.height){
                    item.height=height;
                    place(item.box,track.x,(height-26)/2,cell-3,26);
                    if(state)item.motion.bind(item.box,state,track);
                }
            }
            if(state)continue;
            // Removing a cell to make room for native icons must take effect
            // before the next frame. Never cover a neighboring badge.
            item.fade.set(item.box,render,can_animate_ && render?
                          std::min(160u,settings_.behavior.duration):0,now);
        }
    }
    static xaml::FrameworkElement icon_child(const xaml::DependencyObject& node,int depth=0){
        using Tree=xaml::Media::VisualTreeHelper;
        if(depth>3)return nullptr;
        const auto count=Tree::GetChildrenCount(node);
        for(int j=0;j<count;++j){
            auto child=Tree::GetChild(node,j).try_as<xaml::FrameworkElement>();
            if(!child || child.Visibility()!=xaml::Visibility::Visible)continue;
            if(child.Name()==L"Icon" && child.ActualWidth()>1 && child.ActualHeight()>1)return child;
            if(auto inner=icon_child(child,depth+1))return inner;
        }
        return nullptr;
    }
    void magnify(double x,bool hot,std::uint64_t now){
        if(!settings_.behavior.magnet || !can_animate_){clear_zoom();return;}
        xaml::FrameworkElement element{nullptr};
        if(hot){
            auto n=xaml::Media::VisualTreeHelper::GetChildrenCount(repeater_);
            for(int i=0;i<n;++i){
                auto item=xaml::Media::VisualTreeHelper::GetChild(repeater_,i).try_as<xaml::FrameworkElement>();
                if(!item || item.Visibility()!=xaml::Visibility::Visible || item.ActualWidth()<=0 || item.ActualHeight()<=0)continue;
                const auto point=motion::layout_position(item,root_);
                if(point.Y+item.ActualHeight()<=0 || point.Y>=available_height_)continue;
                const double left=point.X+groups_[1].shift;
                if(x>=left && x<left+item.ActualWidth()){element=item;break;}
            }
        }
        const auto duration=std::clamp(settings_.animation_ms,80u,160u);
        const auto scale_for=[&](const Zoom& zoom){
            const bool icon=zoom.layer.element!=zoom.owner;
            const auto requested=hover_scale(settings_.behavior.magnet_level,icon);
            const double h=zoom.layer.element.ActualHeight();
            return icon && h>0?std::clamp((available_height_-8)/h,1.,requested):requested;
        };
        bool matched=false;
        for(auto it=zooms_.begin();it!=zooms_.end();){
            // Explorer may recycle a button while its release animation runs.
            // Drop only that transform if the item has left the repeater.
            bool remove=false;
            try{
                if(xaml::Media::VisualTreeHelper::GetParent(it->owner)!=repeater_ ||
                   !xaml::Media::VisualTreeHelper::GetParent(it->layer.element))remove=true;
                else if(it->owner==element){
                    const auto scale=scale_for(*it);
                    if(it->release_at || std::abs(scale-it->scale)>.001)it->layer.scale(scale,duration);
                    it->scale=scale;
                    it->release_at=0;matched=true;
                }else if(!it->release_at){
                    it->layer.scale(1.,duration);it->release_at=now+duration;
                }else remove=now>=it->release_at;
            }catch(const winrt::hresult_error&){remove=true;}
            if(remove){
                it->layer.clear();it=zooms_.erase(it);continue;
            }
            ++it;
        }
        if(element && !matched){
            auto& zoom=zooms_.emplace_back();
            try{
                auto icon=icon_child(element);
                if(!icon && element.ActualWidth()>82){zooms_.pop_back();return;}
                zoom.owner=element;
                zoom.layer.attach(icon?icon:element);
                zoom.scale=scale_for(zoom);
                zoom.layer.scale(zoom.scale,duration);
            }
            catch(const winrt::hresult_error&){zoom.layer.clear();zooms_.pop_back();}
        }
    }
    void strip(unsigned i,bool show,bool hovered,double center,double progress,Color accent,bool dark){
        const auto& b=settings_.behavior;
        auto& strip=strips_[i];auto& fill=fills_[i];
        show=show && b.thickness && b.alpha;
        const auto now=GetTickCount64();
        const auto duration=can_animate_?std::min(150u,b.duration):0;
        indicator_fades_[i].set(strip,show,duration,now,hovered?1.f:b.alpha/100.f);
        if(!show)return;
        const bool vertical=slide_side(b,i);
        const double length=std::min<double>(vertical?available_height_-10:root_.ActualWidth(),b.length*(hovered?1.16:1));
        const double h=b.thickness;
        if(vertical)place(strip,i?root_.ActualWidth()-h-1:1,(available_height_-length)/2,h,length);
        else place(strip,std::clamp(center-length/2,0.,root_.ActualWidth()-length),available_height_-h-1,length,h);
        round_border(strip,h/2);round_border(fill,h/2);
        const auto base=rgb(strip_color(b.color,dark));
        paint_border(strip,base);
        if(i==1 && live_.attention_until>now){progress=1;accent={255,255,185,68};}
        if(i==2){
            SYSTEM_POWER_STATUS power{};
            const bool low=GetSystemPowerStatus(&power) && power.ACLineStatus==0 && power.BatteryLifePercent<16;
            if(low || live_.muted){progress=1;accent=low?Color{255,255,100,85}:Color{255,144,160,190};}
        }
        visible(fill,progress>0);
        if(progress>0){paint_border(fill,accent);const double amount=length*std::min(progress,1.);
            const auto w=vertical?h:amount,fh=vertical?amount:h;
            if(!std::isfinite(fill.Width()) || std::abs(fill.Width()-w)>.2)fill.Width(w);
            if(!std::isfinite(fill.Height()) || std::abs(fill.Height()-fh)>.2)fill.Height(fh);
        }
    }
    void layout_shadows(Number depth,double width,double player_width,double top,double height){
        // The host is local to the animated parent. It must never fade on a
        // second clock or be moved to the final screen position during a reveal.
        motion::IslandSurface* surfaces[]{media_surface_.get(),app_surface_.get(),tray_surface_.get()};
        for(unsigned i=0;i<3;++i){
            const auto& host=shadows_[i];
            visible(host,depth!=0);
            if(!depth)continue;
            place(host,-5,(i?top:0.)-5,(i?width:player_width)+10,height+10);
            surfaces[i]->shade(host,depth);
        }
    }
    void decorate(unsigned i,bool show,double x,bool hover){
        const auto& b=settings_.behavior;
        const auto bounds=groups_[i].bounds;
        const auto duration=can_animate_?std::min(140u,settings_.animation_ms):0;
        auto& surface=i==0?media_surface_:i==1?app_surface_:tray_surface_;
        const auto origin=i==0?bounds.x:groups_[i].shift;
        const bool light=show && b.glint && hover && bounds.width>36;
        surface->highlight(light,x-origin,custom_dark(settings_,native_dark_),duration,b.glint_level);
    }
    // Borrow the app group only for the lifetime of a native layout notice.
    // Restore Explorer's bindings on expiry, pointer entry or a mode change.
    void overlay_apps(bool show,Number duration,std::uint64_t now){
        auto& apps=groups_[1];
        if(show){
            if(!apps.content.element)apps.content.attach(repeater_);
            restore_apps_at_=0;
        }else if(!apps.content.element)return;
        else if(!duration || (restore_apps_at_ && now>=restore_apps_at_)){
            apps.reset();restore_apps_at_=0;return;
        }else if(!restore_apps_at_)restore_apps_at_=now+duration;
        auto fade=settings_.behavior;fade.motion=2;fade.duration=duration;fade.intro=0;
        apps.set(!show,fade,available_height_,duration!=0,1);
    }
    bool has_focus(const xaml::FrameworkElement& owner,bool keyboard_only=false)const noexcept{
        try{
            auto node=xaml::Input::FocusManager::GetFocusedElement(root_.XamlRoot()).try_as<xaml::DependencyObject>();
            const auto control=node.try_as<ui::Control>();
            if(keyboard_only && (!control || control.FocusState()!=xaml::FocusState::Keyboard))return false;
            if(control && control.FocusState()==xaml::FocusState::Pointer)return false;
            for(unsigned depth=0;node && depth<40;++depth){
                if(node==owner)return true;
                if(node==root_)break;
                node=xaml::Media::VisualTreeHelper::GetParent(node);
            }
        }catch(...){}
        return false;
    }
    void update_region(double width,double height,double scale,std::uint64_t now,bool alert){
        const auto& b=settings_.behavior;
        if(settings_.mode!=AppearanceMode::islands || (!visual_hide(b.hide) && !(b.dock && minimal_clock(b)))){
            region_.restore();return;
        }
        const auto keep=[&](unsigned i){return groups_[i].target.value_or(true) || now<groups_[i].moving_until;};
        const bool player=player_present_ && keep(0),apps=keep(1) || alert,tray=keep(2);
        if(player && apps && tray){region_.restore();return;}
        motion::BarRegion shape;
        shape.width=std::lround(width*scale);shape.height=std::lround(height*scale);
        const double handle=b.alpha && b.thickness?b.thickness+2.:0.;
        shape.bottom=std::max(1L,std::lround(handle*scale));
        const auto left=groups_[0].bounds,middle=groups_[1].bounds,right=groups_[2].bounds;
        if(player)shape.include(0,slide_side(b,0)?0:left.x-10,left.right()+10,scale);
        if(apps){
            const auto span=alert?std::max(180.,middle.width*.5):middle.width*.5;
            shape.include(1,middle.mid()-span-12,middle.mid()+span+12,scale);
            if(widget_bounds_.width>0)shape.include(3,widget_bounds_.x-5,widget_bounds_.right()+5,scale);
        }
        if(tray || groups_[2].folded){
            const auto slot=tray?battery_space_:clock_space_;
            const auto count=b.devices?peripherals::fit(live_.batteries,slot.width):0;
            const auto start=tray?right.x:motion::clock_bounds(right,width).x;
            const auto badge=slot.right()-peripherals::badge_width*static_cast<double>(count);
            shape.include(2,(count?std::min(start,badge):start)-10,slide_side(b,2)?width:right.right()+10,scale);
        }
        if(slide_side(b,0) && player_present_)shape.include(4,0,handle,scale);
        if(slide_side(b,2))shape.include(5,width-handle,width,scale);
        region_.update(bar_,shape,now);
    }
    void interact(){
        if(!active_ || !bar_ || !IsWindow(bar_) || available_height_<20 || root_.ActualWidth()<200)return;
        const auto& b=settings_.behavior;
        const auto now=GetTickCount64();
        const auto screen=monitor_info(bar_).rcMonitor;
        const auto foreground=GetForegroundWindow();
        const bool full=fullscreen(foreground,screen);
        const bool overflow=window_class_is(foreground,L"TopLevelWindowForOverflowXamlIsland");
        const bool xaml_popup=window_class_is(foreground,L"Xaml_WindowedPopupClass");
        // Explorer can take focus on a click in a transparent part of its window.
        // Keep testing the application underneath, including a restore or minimize.
        if(foreground && foreground!=bar_ && !overflow && !xaml_popup)last_window_=foreground;
        const bool maximized=last_window_ && IsZoomed(last_window_) && !IsIconic(last_window_) &&
            IsWindowVisible(last_window_) && MonitorFromWindow(last_window_,MONITOR_DEFAULTTONULL)==MonitorFromWindow(bar_,MONITOR_DEFAULTTONEAREST);
        if(maximized!=maximized_){maximized_=maximized;if(b.adapt)restyle();}
        const auto dark=custom_dark(settings_,frame_.ActualTheme()==xaml::ElementTheme::Dark);
        const auto accent=cover_accent_.value_or(Color{255,76,164,246});
        const auto& timeline=latest_snapshot_.timeline;
        const auto current=timeline.current();
        const double progress=player_present_ && timeline.known_duration()?timeline.ratio(current):0.;
        if(const auto shared=commands_.shared){
            const LONG seq=shared->live_sequence;MemoryBarrier();const auto event=shared->live;MemoryBarrier();
            if(!(seq&1) && seq==shared->live_sequence)live_=event;
            if(allow_player_ && now-last_sample_>=125){
                last_sample_=now;
                InterlockedExchange(&shared->progress,player_present_ && timeline.known_duration()?static_cast<LONG>(progress*1000):-1);
                InterlockedExchange(&shared->accent,RGB(accent.R,accent.G,accent.B));
                InterlockedExchange(&shared->position_ms,static_cast<LONG>((current-timeline.start)/10000));
                if(expanded_)expanded_->lines(live_);
            }
        }
        POINT cursor{};if(!GetCursorPos(&cursor) || !ScreenToClient(bar_,&cursor))return;
        const double scale=root_.XamlRoot().RasterizationScale();
        const auto x=cursor.x/scale,y=cursor.y/scale,width=root_.ActualWidth(),height=available_height_;
        const bool inside=x>=0 && x<width && y>=0 && y<height;
        const bool edge_hover=inside && y>=height-std::max(9u,b.thickness+5);
        const bool dragging=(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
        const bool popup=expanded_ && expanded_->engaged();
        const bool flash=now<announce_until_ && !full && player_present_;
        const bool islands=settings_.mode==AppearanceMode::islands;
        const bool alert=(b.alerts || (b.wheel && live_.level>=0 && b.profile!=presentation && b.profile!=gaming)) && live_.until>now && !full;
        const auto player=groups_[0].bounds;
        const bool enter=inside && player_present_ && groups_[0].target.value_or(true) &&
                         player.contains(x,mini_hover_.expanded?5.:0.);
        if(b.mini && mini_hover_.update(now,enter,x-player.x,popup || flash || force_until_>now))request_layout();
        if(mini_ && player_present_){
            if(!ring_.Stroke() || ring_.Stroke().as<Brush>().Color()!=accent)ring_.Stroke(Brush{accent});
            if(std::abs(ring_.StrokeDashArray().GetAt(0)-progress*50.26)>.05)ring_.StrokeDashArray().SetAt(0,progress*50.26);
        }
        if(!decorated_ && !b.alerts && !b.wheel && !b.devices)return;
        GUITHREADINFO gui{};gui.cbSize=sizeof(gui);
        const bool menu=GetGUIThreadInfo(GetCurrentThreadId(),&gui) && (gui.hwndMenuOwner || gui.hwndCapture || (gui.flags&GUI_INMENUMODE));
        const bool focus=foreground==bar_ || (gui.hwndFocus && GetAncestor(gui.hwndFocus,GA_ROOT)==bar_ && foreground && GetWindowThreadProcessId(foreground,nullptr)==GetCurrentThreadId());
        const IslandInteraction interaction{dragging && (!full || inside),menu || overflow || xaml_popup,
            focus && !popup && has_focus(repeater_,true)};
        const bool group=b.hide==together;
        const bool auto_hide=visual_hide(b.hide);
        const bool compact=minimal_clock(b);
        const auto time=motion::clock_bounds(groups_[2].bounds,width);
        const bool clock_hover=compact && inside && time.contains(x,6);
        const bool returning=compact && inside && tray_motion_.returning(time,x,now);
        const bool over_player=inside && player_present_ && motion::player_hitbox(player,!islands).contains(x);
        const bool tray_overflow=overflow && MonitorFromWindow(foreground,MONITOR_DEFAULTTONULL)==MonitorFromWindow(bar_,MONITOR_DEFAULTTONEAREST);
        const bool shared_hover=inside && (edge_hover || clock_hover || groups_[1].gate.visible);
        const double top=std::min(settings_.inset,std::max(0.,(height-32)/2)),body=height-2*top;
        const Number rules[]{b.player,b.apps,b.tray};
        const bool conditions[]{latest_snapshot_.playing,!maximized,false};
        const bool tray_focus=focus && !popup && has_focus(tray_);
        const bool keep_tray=keep_tray_visible(b,maximized,full);
        const bool hold=interaction.hold(groups_[1].gate.visible) || popup || flash || alert ||
                        force_until_>now || returning || tray_focus || tray_overflow;
        if(group && !full)groups_[1].gate.update(hold || shared_hover,hold,now,b);
        for(unsigned i=0;i<3;++i){
            if(!islands && (i!=2 || !compact))continue;
            auto& g=groups_[i];const auto bounds=g.bounds;
            const bool present=i || player_present_;
            const bool hover=inside && bounds.contains(x,6);
            const bool time_only=i==2 && compact;
            const bool sliding=slide_side(b,i);
            const bool peek=i==2 && edge_clock(b);
            const bool side_over=sliding && inside && motion::side_hover(i,x,width,
                peek && !peek_.expanded?time:bounds,peek?peek_.gate.visible:g.gate.visible);
            bool local_hold=false;
            if(i==0)local_hold=(g.gate.visible && (interaction.pressed || menu || xaml_popup)) || popup || flash || force_until_>now;
            else if(i==1)local_hold=interaction.hold(g.gate.visible) || alert;
            else{
                const TrayInteraction tray_input{
                    dragging && (clock_hover || (hover && g.gate.visible)),
                    tray_focus,tray_overflow,menu || xaml_popup,
                    popup || (dragging && over_player)
                };
                local_hold=returning || tray_input.hold(g.gate.visible);
            }
            const bool over_indicator=edge_hover && std::abs(x-bounds.mid())<=b.length*.58;
            const bool wake=sliding?side_over:time_only?(clock_hover || (hover && (edge_hover || g.gate.visible)) ||
                                        (group && edge_hover && !over_player && !popup)):
                (over_indicator || (hover && (edge_hover || g.gate.visible)));
            // Even in grouped mode the clock has its own expanded state.
            const bool shared_gate=group && !time_only;
            if(peek){
                g.gate.visible=peek_.update(side_over,local_hold || dragging,keep_tray || tray_focus || tray_overflow,full,now,b);
            }else if(!shared_gate){
                const bool fixed=(!auto_hide && !time_only) || (i==2 && keep_tray);
                const auto want=wants_open(time_only?automatic:rules[i],wake,local_hold,conditions[i]);
                g.gate.update(fixed || want,fixed || local_hold,now,b);
            }
            const bool shown=(!full || !auto_hide || (shared_gate?hold:local_hold)) && (shared_gate?groups_[1].gate.visible:g.gate.visible);
            auto motion_style=b;
            if(started_)motion_style.intro=0;
            const bool clock=time_only && !shown && !full && (!peek || peek_.gate.visible);
            if(time_only)motion_style.duration=motion::clock_period(b,settings_.animation_ms);
            if(time_only){
                const auto period=can_animate_ && !full?motion_style.duration:0;
                tray_motion_.update(shown,bounds.width-time.width,period,now);
                if(islands)tray_surface_->follow_clock(width,width-settings_.inset,top,bounds.width,body,tray_motion_.state());
                if(!full)update_clock(now);
                visible(clock_badge_,!full);
                if(clock_badge_.IsHitTestVisible()!=(peek && clock))clock_badge_.IsHitTestVisible(peek && clock);
            }
            const auto previous=g.target;
            const auto slide=!sliding?0.:i==0?-bounds.right()-8:width-bounds.x+8+
                (b.devices?peripherals::badge_width*static_cast<double>(peripherals::fit(live_.batteries,battery_space_.width)):0.);
            g.set(shown && !(i==1 && alert),motion_style,height,can_animate_ && (!time_only || g.target.has_value() || motion_style.intro),
                  i,clock,time_only,slide);
            if(islands && b.merge && previous!=g.target)request_layout();
            if(islands)decorate(i,(shown || clock) && present && !(i==1 && alert),x,clock?clock_hover:hover);
            const bool indicator=auto_hide && present && !shown && !clock && !full && (!group || i==1);
            strip(i,indicator,sliding?side_over:group?edge_hover:edge_hover && hover,group?width/2:bounds.mid(),b.progress && (group || !i)?progress:0.,accent,dark);
            if(i==1)magnify(x,hover && shown && !alert,now);
        }
        started_=true;
        if(b.devices){
            const bool show=!full && (!auto_hide || compact || slide_side(b,2) || groups_[2].target.value_or(true));
            update_devices(show,height,islands?dark:frame_.ActualTheme()==xaml::ElementTheme::Dark,now);
        }
        const auto apps=groups_[1].bounds;
        const bool layout_notice=settings_.mode==AppearanceMode::player_only && live_.notice_kind==NoticeKind::keyboard_layout;
        const auto notice=motion::notice_bounds(width,apps,notice_space_,islands || layout_notice);
        const bool over_icons=inside && (apps.contains(x) || notice.contains(x));
        if(alert && layout_notice && over_icons)dismissed_layout_=live_.until;
        const bool dismissed=layout_notice && live_.until==dismissed_layout_;
        const bool show_alert=alert && !dismissed && notice.width>0;
        const auto duration=can_animate_ && !full && !dismissed?b.duration/2:0;
        if(settings_.mode==AppearanceMode::player_only)overlay_apps(show_alert && layout_notice,duration,now);
        notice_fade_.set(notice_,show_alert,duration,now);
        update_region(width,height,scale,now,show_alert);
        if(show_alert){
            std::wstring label=live_.alert;
            if(live_.level>=0)label+=L"   "+std::to_wstring(live_.level)+L"%";
            if(notice_text_.Text()!=label)notice_text_.Text(label);
            place(notice_,notice.x,top,notice.width,body);
        }
    }
