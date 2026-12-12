    // All of these objects belong to this XamlRoot's dispatcher.
    using Color=winrt::Windows::UI::Color;
    using Brush=xaml::Media::SolidColorBrush;
    std::array<motion::Group,3> groups_;
    std::array<ui::Border,3> strips_,fills_,highlights_;
    std::array<std::array<ui::Border,3>,3> shadows_;
    ui::Canvas hints_;
    ui::Border notice_,clock_badge_;
    ui::TextBlock notice_text_,clock_text_;
    xaml::Shapes::Ellipse ring_;
    xaml::DispatcherTimer pulse_{nullptr};
    winrt::event_token pulse_tick_{},wheel_token_{};
    xaml::FrameworkElement magnified_{nullptr};
    anim::Storyboard zoom_{nullptr};
    HWND bar_=nullptr;
    bool allow_player_=true,mini_=false,mini_hover_=false,maximized_=false,can_animate_=false;
    bool player_present_=false,decorated_=false,started_=false;
    std::uint64_t announce_until_=0,force_until_=0,last_sample_=0;
    LiveState live_{};
    double available_height_=0;
    std::wstring last_title_;

    static bool custom_dark(const Settings& s,bool system){
        return s.behavior.theme==dark_glass || (s.behavior.theme==scheduled?s.night!=0:system);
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
    void show_hint(const ui::Border& item,bool show){
        const bool appear=show && item.Visibility()!=xaml::Visibility::Visible;
        visible(item,show);
        if(!appear || !can_animate_ || !settings_.behavior.duration)return;
        const auto visual=xaml::Hosting::ElementCompositionPreview::GetElementVisual(item);
        const auto c=visual.Compositor();
        auto fade=c.CreateScalarKeyFrameAnimation();
        fade.InsertKeyFrame(0,0);
        fade.InsertKeyFrame(.25f,0);
        fade.InsertKeyFrame(1,static_cast<float>(item.Opacity()),c.CreateCubicBezierEasingFunction({.22f,0},{.25f,1}));
        fade.Duration(std::chrono::milliseconds(settings_.behavior.duration));
        visual.StartAnimation(L"Opacity",fade);
    }
    static void round_border(const ui::Border& item,double radius){
        if(item.CornerRadius().TopLeft!=radius)item.CornerRadius({radius,radius,radius,radius});
    }
    void create_hints(){
        ui::Grid::SetColumnSpan(hints_,128);ui::Grid::SetRowSpan(hints_,128);ui::Canvas::SetZIndex(hints_,600);
        hints_.IsHitTestVisible(false);panel_.Children().Append(hints_);
        for(unsigned i=0;i<3;++i){
            for(auto shadow:shadows_[i]){shadow.IsHitTestVisible(false);visible(shadow,false);canvas_.Children().InsertAt(0,shadow);}
            strips_[i].Child(fills_[i]);fills_[i].HorizontalAlignment(xaml::HorizontalAlignment::Left);
            for(auto item:{strips_[i],highlights_[i]}){visible(item,false);hints_.Children().Append(item);}
        }
        ring_.Width(34);ring_.Height(34);ring_.StrokeThickness(2);
        ring_.StrokeDashArray(xaml::Media::DoubleCollection{});ring_.StrokeDashArray().Append(0);ring_.StrokeDashArray().Append(60);
        ring_.StrokeStartLineCap(xaml::Media::PenLineCap::Round);
        xaml::Media::RotateTransform rotate;rotate.Angle(-90);rotate.CenterX(17);rotate.CenterY(17);ring_.RenderTransform(rotate);
        ring_.IsHitTestVisible(false);visible(ring_,false);player_hit_area_.Children().Append(ring_);
        for(auto block:{notice_text_,clock_text_}){
            block.HorizontalAlignment(xaml::HorizontalAlignment::Center);block.VerticalAlignment(xaml::VerticalAlignment::Center);
            block.FontSize(13);block.TextTrimming(xaml::TextTrimming::CharacterEllipsis);block.Margin({8,0,8,0});
        }
        notice_.Child(notice_text_);clock_badge_.Child(clock_text_);
        for(auto item:{notice_,clock_badge_}){visible(item,false);hints_.Children().Append(item);}
        const auto weak=weak_from_this();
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
        try{if(zoom_)zoom_.Stop();}catch(...){}
        zoom_=nullptr;magnified_=nullptr;
    }
    void reset_interaction()noexcept{
        clear_zoom();
        for(auto& g:groups_)g.reset();
        try{
            for(unsigned i=0;i<3;++i){
                visible(strips_[i],false);visible(highlights_[i],false);
                for(const auto& shadow:shadows_[i])visible(shadow,false);
            }
            visible(clock_badge_,false);visible(notice_,false);visible(ring_,false);
            if(pulse_)pulse_.Stop();
        }catch(...){}
        decorated_=false;mini_hover_=false;
    }
    void close_interaction()noexcept{
        reset_interaction();
        try{
            if(pulse_)pulse_.Tick(pulse_tick_);
            if(player_hit_area_ && wheel_token_.value)player_hit_area_.PointerWheelChanged(wheel_token_);
            std::uint32_t index=0;if(panel_ && panel_.Children().IndexOf(hints_,index))panel_.Children().RemoveAt(index);
        }catch(...){}
        pulse_=nullptr;
    }
    void setup_interaction(){
        const auto& b=settings_.behavior;
        const bool islands=settings_.mode==AppearanceMode::islands;
        const bool follows_mouse=b.hide==together || b.hide==separate || b.glint || b.magnet || b.alerts || b.wheel;
        if(islands && (follows_mouse || b.shadow || b.intro || b.center!=50 || b.left || b.right)){
            groups_[0].content.attach(player_canvas_);
            groups_[1].content.attach(repeater_);groups_[1].background.attach(apps_border_);
            groups_[2].content.attach(tray_);groups_[2].background.attach(tray_border_);
            decorated_=true;
        }
        if((islands && follows_mouse) || b.mini || b.lyrics || b.hide==edge || b.announce || b.adapt){
            pulse_.Interval(std::chrono::milliseconds((!follows_mouse && !b.mini) || (settings_.on_battery && b.saver)?125:40));pulse_.Start();
        }
    }
    void magnify(double x,bool hot){
        xaml::FrameworkElement element{nullptr};
        if(hot && settings_.behavior.magnet && can_animate_){
            auto n=xaml::Media::VisualTreeHelper::GetChildrenCount(repeater_);
            for(int i=0;i<n;++i){
                auto item=xaml::Media::VisualTreeHelper::GetChild(repeater_,i).try_as<xaml::FrameworkElement>();
                if(!item || item.ActualWidth()<=0 || item.ActualWidth()>82)continue;
                const double left=motion::layout_position(item,root_).X+groups_[1].shift;
                if(x>=left && x<left+item.ActualWidth()){element=item;break;}
            }
        }
        if(magnified_==element)return;
        clear_zoom();
        if(element){
            xaml::Media::ScaleTransform scale;scale.CenterX(element.ActualWidth()/2);scale.CenterY(element.ActualHeight()/2);
            scale.ScaleX(1.13);scale.ScaleY(1.13);
            zoom_=motion::hold(element,L"RenderTransform",scale);magnified_=element;
        }
    }
    void strip(unsigned i,bool show,bool hovered,double center,double progress,Color accent,bool dark){
        const auto& b=settings_.behavior;
        auto& strip=strips_[i];auto& fill=fills_[i];
        show=show && b.thickness && b.alpha;
        if(!show){visible(strip,false);return;}
        const double length=std::min<double>(root_.ActualWidth(),b.length*(hovered?1.16:1));
        const double h=b.thickness;
        place(strip,std::clamp(center-length/2,0.,root_.ActualWidth()-length),available_height_-h-1,length,h);
        round_border(strip,h/2);round_border(fill,h/2);
        const auto base=rgb(strip_color(b.color,dark));
        paint_border(strip,base);const double alpha=hovered?1:b.alpha/100.;
        if(std::abs(strip.Opacity()-alpha)>.001)strip.Opacity(alpha);
        show_hint(strip,true);
        const auto now=GetTickCount64();
        if(i==1 && live_.attention_until>now){progress=1;accent={255,255,185,68};}
        if(i==2){
            SYSTEM_POWER_STATUS power{};
            const bool low=GetSystemPowerStatus(&power) && power.ACLineStatus==0 && power.BatteryLifePercent<16;
            if(low || live_.muted){progress=1;accent=low?Color{255,255,100,85}:Color{255,144,160,190};}
        }
        visible(fill,progress>0);
        if(progress>0){paint_border(fill,accent);const double amount=length*std::min(progress,1.);
            if(!std::isfinite(fill.Width()) || std::abs(fill.Width()-amount)>.2)fill.Width(amount);}
    }
    void decorate(unsigned i,bool show,double x,bool hover,double top,double height){
        const auto& b=settings_.behavior;
        const auto bounds=groups_[i].bounds;
        const auto radius=settings_.advanced?settings_.radii[i]:settings_.radius;
        for(int j=0;j<3;++j){
            auto shadow=shadows_[i][j];visible(shadow,show && b.shadow);
            if(!show || !b.shadow)continue;
            const double d=(j+1)*1.25;
            place(shadow,bounds.x-d,top-d+1.5,bounds.width+2*d,height+2*d);round_border(shadow,radius+d);
            paint_border(shadow,Color{static_cast<BYTE>(b.shadow*(3-j)*.20),0,0,0});
        }
        const auto gleam=highlights_[i];const bool light=show && b.glint && hover && bounds.width>36;
        visible(gleam,light);
        if(light){place(gleam,std::clamp(x-14,bounds.x+4,bounds.x+bounds.width-32),top,28,1.5);paint_border(gleam,{175,255,255,255});round_border(gleam,1);}
    }
    void interact(){
        if(!active_ || !bar_ || !IsWindow(bar_) || available_height_<20 || root_.ActualWidth()<200)return;
        const auto& b=settings_.behavior;
        const auto now=GetTickCount64();
        const auto screen=monitor_info(bar_).rcMonitor;
        const auto foreground=GetForegroundWindow();
        const bool full=fullscreen(foreground,screen);
        const bool maximized=IsZoomed(foreground) && MonitorFromWindow(foreground,MONITOR_DEFAULTTONULL)==MonitorFromWindow(bar_,MONITOR_DEFAULTTONEAREST);
        if(maximized!=maximized_ && b.adapt){maximized_=maximized;restyle();}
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
        const bool alert=decorated_ && (b.alerts || (b.wheel && live_.level>=0 && b.profile!=presentation && b.profile!=gaming)) && live_.until>now && !full;
        const bool enter=inside && x>=groups_[0].bounds.x && x<=groups_[0].bounds.x+groups_[0].bounds.width;
        const bool expand=(enter && groups_[0].target.value_or(true)) || popup || flash || force_until_>now;
        if(b.mini && mini_hover_!=expand){mini_hover_=expand;request_layout();}
        if(mini_ && player_present_){
            if(!ring_.Stroke() || ring_.Stroke().as<Brush>().Color()!=accent)ring_.Stroke(Brush{accent});
            if(std::abs(ring_.StrokeDashArray().GetAt(0)-progress*50.26)>.05)ring_.StrokeDashArray().SetAt(0,progress*50.26);
        }
        if(!decorated_)return;
        GUITHREADINFO gui{};gui.cbSize=sizeof(gui);
        const bool menu=GetGUIThreadInfo(GetCurrentThreadId(),&gui) && (gui.hwndMenuOwner || gui.hwndCapture || (gui.flags&GUI_INMENUMODE));
        const bool focus=foreground==bar_ || (gui.hwndFocus && GetAncestor(gui.hwndFocus,GA_ROOT)==bar_ && foreground && GetWindowThreadProcessId(foreground,nullptr)==GetCurrentThreadId());
        const bool protect=menu || focus || window_class_is(foreground,L"TopLevelWindowForOverflowXamlIsland") ||
            window_class_is(foreground,L"Xaml_WindowedPopupClass") || (dragging && inside);
        const bool group=b.hide==together;
        const bool auto_hide=group || b.hide==separate;
        const bool shared_hover=inside && (edge_hover || groups_[1].gate.visible);
        const double top=std::min(settings_.inset,std::max(0.,(height-32)/2)),body=height-2*top;
        const Number rules[]{b.player,b.apps,b.tray};
        const bool conditions[]{latest_snapshot_.playing,!maximized,false};
        const bool hold=protect || popup || flash || alert || force_until_>now;
        const bool shared_want=hold || shared_hover || (dragging && groups_[1].gate.visible);
        if(group && !full)groups_[1].gate.update(shared_want,hold,now,b);
        for(unsigned i=0;i<3;++i){
            auto& g=groups_[i];const auto bounds=g.bounds;
            const bool present=i || player_present_;
            const bool hover=inside && x>=bounds.x-6 && x<bounds.x+bounds.width+6;
            const bool local_hold=protect || (!i && (popup || flash || force_until_>now)) || (i==1 && alert);
            const bool over_indicator=edge_hover && std::abs(x-bounds.mid())<=b.length*.58;
            const bool wake=over_indicator || (hover && (edge_hover || g.gate.visible || (i==2 && b.tray==contextual)));
            if(!group){
                const auto want=wants_open(rules[i],wake,local_hold || (dragging && g.gate.visible),conditions[i]);
                g.gate.update(!auto_hide || want,!auto_hide || local_hold,now,b);
            }
            const bool shown=(!full || !auto_hide || protect || popup) && (group?groups_[1].gate.visible:g.gate.visible);
            auto motion_style=b;
            if(started_)motion_style.intro=0;
            g.set(shown && !(i==1 && alert),motion_style,height,can_animate_,i);
            decorate(i,shown && present && !(i==1 && alert),x,hover,top,body);
            const bool clock=i==2 && !group && b.tray==contextual && !shown && !full;
            const bool indicator=auto_hide && present && !shown && !clock && !full && (!group || i==1);
            strip(i,indicator,group?edge_hover:edge_hover && hover,group?width/2:bounds.mid(),b.progress && (group || !i)?progress:0.,accent,dark);
            if(i==1)magnify(x,hover && shown && !alert);
            if(i==2){
                show_hint(clock_badge_,clock);
                if(clock){
                    SYSTEMTIME time{};GetLocalTime(&time);wchar_t text[16]{};swprintf_s(text,L"%02u:%02u",static_cast<unsigned>(time.wHour),static_cast<unsigned>(time.wMinute));
                    if(clock_text_.Text()!=text)clock_text_.Text(text);
                    place(clock_badge_,bounds.x+bounds.width-64,(height-26)/2,64,26);
                }
            }
        }
        started_=true;
        show_hint(notice_,alert);
        if(alert){
            std::wstring label=live_.alert;
            if(live_.level>=0)label+=L"   "+std::to_wstring(live_.level)+L"%";
            if(notice_text_.Text()!=label)notice_text_.Text(label);
            const auto w=std::min(width-24,std::clamp(groups_[1].bounds.width,156.,360.));
            place(notice_,std::clamp(groups_[1].bounds.mid()-w/2,0.,width-w),top,w,body);
        }
    }
