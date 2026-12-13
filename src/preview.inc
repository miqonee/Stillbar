    std::array<RECT,3> preview_bounds{};
    ULONGLONG demo_start=0,effects_start=0,preview_next_minute=0;
    Option preview_option=nullptr;
    POINT preview_pointer{-1,-1};
    bool preview_hover=false,preview_tapped=false;
    islands::Gate preview_gate{false};
    islands::motion::TrayTiming preview_reveal;
    static constexpr UINT preview_timer=7;
    void animate_preview(Option option=nullptr){
        demo_start=effects_start=0;
        if(page==6){effects_start=GetTickCount64();preview_option=option;}
        else demo_start=GetTickCount64();
        SetTimer(window,preview_timer,16,nullptr);
    }
    double preview_clock(const islands::Behavior& b,unsigned duration){
        const auto tick=GetTickCount64();
        const bool clock_only=islands::minimal_clock(b);
        const bool requested=islands::edge_clock(b)?preview_tapped:preview_hover || demo_start;
        const bool open=preview_gate.update(!clock_only || requested,!clock_only || demo_start || preview_tapped,tick,b);
        preview_reveal.update(open,clock_only?duration:0,tick);
        if(preview_gate.waiting || preview_reveal.moving(tick))SetTimer(window,preview_timer,16,nullptr);
        else if(!demo_start && !effects_start)KillTimer(window,preview_timer);
        return preview_reveal.progress(tick);
    }
    void preview_light(HDC dc,int width,int height,int pad,COLORREF bar,islands::WidgetEffect effect,bool floating=false){
        using namespace islands::modern;
        if(width<=0 || height<=2*pad || effect==islands::widget_off)return;
        const auto art=RGB(68,107,206);
        const int bar_height=height-2*pad;
        // Render the same corner wash into the preview's back buffer.
        std::vector<DWORD> pixels(static_cast<std::size_t>(width)*bar_height);
        for(int y=0;y<bar_height;++y)for(int x=0;x<width;++x){
            const double u=(x/double(width)-(floating?.13:.018))/(floating?.87:.98);
            const double v=(y/double(bar_height)-(floating?.84:.96))/(floating?1.24:1.49);
            const double falloff=std::max(0.,1.-std::sqrt(u*u+v*v));
            const auto c=blend(bar,art,static_cast<int>(56*falloff*falloff));
            pixels[static_cast<std::size_t>(y)*width+x]=RGB(GetBValue(c),GetGValue(c),GetRValue(c));
        }
        BITMAPINFO info{};auto& h=info.bmiHeader;h.biSize=sizeof(h);h.biWidth=width;h.biHeight=-bar_height;
        h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
        SetDIBitsToDevice(dc,0,pad,width,bar_height,0,0,0,bar_height,pixels.data(),&info,DIB_RGB_COLORS);
        if(effect!=islands::widget_particles)return;
        const auto ink=blend(art,RGB(255,255,255),38);
        for(unsigned i=0;i<islands::motion::spark_count;++i){
            const auto s=islands::motion::spark(i);
            const int x=static_cast<int>(s.x(s.phase)*width),y=pad+static_cast<int>(s.y(s.phase)*bar_height);
            const auto color=blend(bar,ink,static_cast<int>(100*s.opacity(s.phase)));
            const int size=std::max(1,static_cast<int>(s.diameter*px(1)*.16f));
            rounded(dc,{x-size,y-size,x+size,y+size},size,color,color);
        }
    }
    void preview_glint(HDC dc,RECT pill,int radius,int x,COLORREF color,bool dark,islands::Number level){
        using namespace islands::modern;
        const auto saved=SaveDC(dc);
        const auto clip=CreateRoundRectRgn(pill.left,pill.top,pill.right,pill.bottom,2*radius,2*radius);
        if(saved && clip){
            ExtSelectClipRgn(dc,clip,RGN_AND);
            const auto gleam=dark?RGB(202,225,255):RGB(68,129,219);
            const auto band=[&](int width,int height,int alpha){
                for(int j=16;j>0;--j){
                    const auto strength=std::lround(alpha*(17-j)*islands::glint_strength(level)/16.);
                    const auto brush=CreateSolidBrush(blend(color,gleam,strength));
                    const auto prior=SelectObject(dc,brush);
                    const int w=px(width)*j/16,h=std::max(1,px(height)*j/16);
                    Ellipse(dc,x-w,pill.top-h,x+w,pill.top+h);SelectObject(dc,prior);DeleteObject(brush);
                }
            };
            SelectObject(dc,GetStockObject(NULL_PEN));
            band(68,43,32);band(44,4,86);
        }
        if(saved)RestoreDC(dc,saved);
        if(clip)DeleteObject(clip);
    }
    void draw_preview(const DRAWITEMSTRUCT& draw){
        using namespace islands::modern;
        using B=islands::Behavior;
        auto raw=settings;raw.on_battery=battery;raw.night=night;
        auto current=islands::appearance(raw,nullptr);const auto& b=current.behavior;
        const bool floating=current.mode==islands::AppearanceMode::islands;
        const bool compact_clock=islands::minimal_clock(b);
        const long width=draw.rcItem.right,height=draw.rcItem.bottom;
        const auto dc=CreateCompatibleDC(draw.hDC);const auto bitmap=CreateCompatibleBitmap(draw.hDC,width,height);
        const auto old_bitmap=SelectObject(dc,bitmap);
        const auto base=b.theme==islands::wallpaper && wallpaper_rgb?wallpaper_rgb:palette.dark?RGB(35,47,68):RGB(195,218,247);
        const bool dark=floating?islands::theme_dark(b.theme,night!=0,palette.dark):palette.dark;
        const auto ink=dark?RGB(245,245,248):RGB(26,29,38);
        auto style=dark?RGB(29,31,39):RGB(243,246,250);
        if(floating && b.theme==islands::wallpaper && wallpaper_rgb)style=blend(style,wallpaper_rgb,38);
        fill(dc,draw.rcItem,palette.card);rounded(dc,draw.rcItem,px(9),base,base);
        const auto bar=blend(base,style,88);
        if(!floating){
            const int pad=current.compact_background?px(12):px(7);
            fill(dc,{0,pad,width,height-pad},bar);
        }
        const long block=width/4,room=width/8;
        const int clock_width=px(static_cast<int>(islands::motion::time_width));
        const int mini_width=px(static_cast<int>(islands::motion::mini_width));
        const long middle=(width-block)/2+static_cast<long>((static_cast<int>(b.center)-50)*room/60);
        const long left=px(6)+(middle-block-px(9))*b.left/100;
        const long right=width-block-px(6)-(width-2*block-px(9)-middle)*b.right/100;
        const long positions[]{left,middle,right};
        const auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
        double fade=0;
        BOOL animate=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0);
        const auto age=GetTickCount64()-effects_start;
        if(page!=6 || !floating || age>1550)effects_start=0;
        const bool moving=animate && current.animation_ms;
        const auto demo_effect=[&](Option which){return effects_start && (!preview_option || preview_option==which);};
        const double amount=!moving?1.:std::clamp(std::min(age/310.,(1550.-age)/310.),0.,1.);
        const double approach=amount*amount*(3-2*amount);
        POINT pointer=preview_pointer;
        if(page==6 && (demo_effect(&B::magnet) || demo_effect(&B::glint))){
            const double phase=moving?std::clamp((age-100.)/1200.,0.,1.):.65;
            pointer={middle+std::lround(block*(.16+.68*phase)),height/2};
        }
        const auto light=islands::motion::widget_light_mode(b,true,true,current.animation_ms && animate);
        if(current.mode==islands::AppearanceMode::player_only && b.widget_effect){
            preview_light(dc,std::max(0L,std::min(middle-px(8),block+px(34))),height,
                          current.compact_background?px(12):px(7),bar,light);
        }
        if(demo_start){
            const double interval=animate && current.animation_ms?std::max(1u,b.duration):1.;
            const double elapsed=static_cast<double>(GetTickCount64()-demo_start);
            fade=std::clamp(std::min(elapsed/interval,(2*interval+1050-elapsed)/interval),0.,1.);
            fade=fade*fade*(3-2*fade);
            if(elapsed>2*interval+1050)demo_start=0;
        }
        const auto tray_extent=std::max(0L,block-clock_width);
        const auto period=animate?islands::motion::clock_period(b,current.animation_ms):0;
        const auto reveal=preview_clock(b,islands::motion::tray_duration(period,tray_extent*96./dpi));
        const auto tray_offset=compact_clock?std::lround(tray_extent*(1-reveal)):0L;
        SYSTEMTIME time{};GetLocalTime(&time);
        preview_next_minute=GetTickCount64()+(60-time.wSecond)*1000-time.wMilliseconds;
        const auto badge=[&](int x,int y,int size,COLORREF color){
            rounded(dc,{x-size,y-size,x+size,y+size},px(4),color,color);
        };
        for(unsigned i=0;i<3;++i){
            auto& r=preview_bounds[i];r={positions[i],height/2-px(19),positions[i]+block,height/2+px(19)};
            if(!i && current.mode==islands::AppearanceMode::windows)continue;
            const bool sliding=islands::slide_side(b,i);
            const bool folded=i==2 && compact_clock;
            const islands::Number rule[]{b.player,b.apps,b.tray};
            const bool hide=sliding || (!folded && b.hide!=islands::stationary && (b.hide!=islands::separate || rule[i]!=islands::pinned));
            double hidden=hide && page!=6?(b.hide==islands::together && compact_clock?1-reveal:fade):0.;
            if(moving && b.intro && demo_effect(&B::intro)){
                const auto k=std::clamp(1.-(double(age)-i*85.)/std::max(1u,b.duration),0.,1.);
                hidden=k*k*k;
            }
            const int cx=(r.left+r.right)/2;
            const double opacity=islands::surface_opacity(current.advanced?current.opacities[i]:current.opacity,
                b.adapt!=0,demo_effect(&B::adapt) && approach>.3);
            const auto color=blend(base,style,static_cast<int>(100*opacity*(1-hidden)));
            const int radius=px(static_cast<int>(current.advanced?current.radii[i]:current.radius));
            RECT pill=r;
            if(folded)pill.left+=tray_offset;
            if(!i && b.mini){
                pill.left+=static_cast<long>((block-mini_width)*b.left/100.);
                pill.right=pill.left+mini_width;
            }
            if(!i && b.merge && demo_effect(&B::merge))OffsetRect(&pill,std::lround((middle-px(10)-pill.right)*approach),0);
            const auto right_of_player=left+(b.mini?mini_width+std::lround((block-mini_width)*b.left/100.):block);
            if(i==1 && floating && b.merge){
                const auto dx=demo_effect(&B::merge)?std::lround((middle-px(10)-right_of_player)*approach):0L;
                const auto gap=middle-right_of_player-dx;
                if(gap>=0 && gap<px(22))pill.left-=gap+px(15);
                const auto right_gap=right+tray_offset-pill.right;
                if(right_gap>=0 && right_gap<px(22))pill.right+=right_gap+px(15);
            }
            // Match the live layer. Its shadow and content share a bottom-centred pivot.
            const auto compression=!sliding && b.motion==1 && hidden>0 && hidden<1?SaveDC(dc):0;
            const auto slide=sliding?std::lround((i?width-pill.left+px(6):-pill.right-px(6))*hidden):0L;
            if(sliding)OffsetRect(&pill,slide,0);
            else if(compression){
                const auto dx=(1-islands::motion::compressed_x)*hidden,dy=(1-islands::motion::compressed_y)*hidden;
                const XFORM transform{static_cast<float>(1-dx),0,0,static_cast<float>(1-dy),
                    static_cast<float>((pill.left+pill.right)*.5*dx),
                    static_cast<float>((height/2+px(23))*dy+px(islands::motion::compressed_drop)*hidden)};
                SetGraphicsMode(dc,GM_ADVANCED);SetWorldTransform(dc,&transform);
            }else if(b.motion==0)OffsetRect(&pill,0,static_cast<int>(px(29)*hidden));
            if(floating && hidden<1){
                if(b.shadow)for(int depth=4;depth>=1;--depth){
                    auto shadow=pill;InflateRect(&shadow,px(depth),px(depth));OffsetRect(&shadow,0,px(1));
                    const auto shade=blend(base,0,static_cast<int>((5-depth)*15*islands::motion::shadow_strength(b.shadow)*(1-hidden)));
                    rounded(dc,shadow,radius+px(depth),shade,shade);
                }
                rounded(dc,pill,radius,color,drag_index==static_cast<int>(i)?palette.accent:color);
                if(!i && hidden<.01 && light!=islands::widget_off){
                    const auto saved=SaveDC(dc);
                    const auto clip=CreateRoundRectRgn(pill.left+1,pill.top+1,pill.right,pill.bottom,2*radius,2*radius);
                    if(saved && clip){
                        ExtSelectClipRgn(dc,clip,RGN_AND);SetViewportOrgEx(dc,pill.left,pill.top,nullptr);
                        preview_light(dc,pill.right-pill.left,pill.bottom-pill.top,0,color,light,true);
                    }
                    if(saved)RestoreDC(dc,saved);
                    if(clip)DeleteObject(clip);
                }
                if(page==6 && !compression && b.glint && PtInRect(&pill,pointer))preview_glint(dc,pill,radius,pointer.x,color,dark,b.glint_level);
            }
            if(hidden<.35){
                const int y=(pill.top+pill.bottom)/2;
                if(!i){
                    const int x=pill.left+px(b.mini?static_cast<int>(islands::motion::art_center):19);
                    if(b.mini){
                        const auto art=RGB(63,81,163);
                        rounded(dc,{x-px(14),y-px(14),x+px(14),y+px(14)},px(14),art,art);
                        const auto pen=CreatePen(PS_SOLID,px(2),palette.accent);
                        const auto saved=SelectObject(dc,pen);
                        Arc(dc,x-px(16),y-px(16),x+px(16),y+px(16),x-px(16),y+px(8),x,y-px(16));
                        SelectObject(dc,saved);DeleteObject(pen);
                    }else badge(x,y,px(12),RGB(63,81,163));
                    const COLORREF hues[]{RGB(71,224,218),RGB(250,195,109),RGB(249,137,160)};
                    for(int j=-1;j<=1;++j){
                        int span=px(7-std::abs(j)*3);
                        fill(dc,{x+px(j*5)-px(1),y-span,x+px(j*5)+px(1),y+span},hues[j+1]);
                    }
                    if(!b.mini){
                        auto label=pill;label.left+=px(37);label.right-=px(20);
                        DrawTextW(dc,L"Sunset",-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
                    }else{
                        const auto face=blend(floating?color:bar,ink,dark?12:8);
                        rounded(dc,{pill.right-px(28),y-px(13),pill.right-px(2),y+px(13)},px(13),face,face);
                    }
                    const int play_x=pill.right-px(b.mini?15:13);
                    fill(dc,{play_x-px(4),y-px(5),play_x-px(2),y+px(5)},ink);
                    fill(dc,{play_x+px(2),y-px(5),play_x+px(4),y+px(5)},ink);
                }else if(i==1){
                    const int step=std::min<int>(block/5,px(26));
                    const COLORREF hues[]{RGB(21,130,242),RGB(245,170,52),RGB(19,171,160),RGB(124,99,220)};
                    for(int k=0;k<4;++k){
                        const int x=cx+(2*k-3)*step/2;
                        const bool hot=page==6 && moving && b.magnet && PtInRect(&pill,pointer) &&
                                       pointer.x>=x-step/2 && pointer.x<x+step/2;
                        badge(x,y,std::lround(step*.34*(hot?islands::hover_scale(b.magnet_level):1.)),hues[k]);
                        if(k==0){fill(dc,{x-1,y-step/2,x+1,y+step/2},color);fill(dc,{x-step/2,y-1,x+step/2,y+1},color);}
                        if(k==1)fill(dc,{x-step/4,y-step/8,x+step/4,y+step/12},RGB(255,223,146));
                        if(k==2)badge(x,y,px(3),color);
                        if(k==3)fill(dc,{x-1,y-px(4),x+1,y+px(4)},RGB(255,255,255));
                    }
                }else{
                    auto label=pill;label.left=label.right-clock_width;
                    wchar_t clock[16]{},date[16]{};
                    swprintf_s(clock,L"%02u:%02u",static_cast<unsigned>(time.wHour),static_cast<unsigned>(time.wMinute));
                    swprintf_s(date,L"%02u.%02u",static_cast<unsigned>(time.wDay),static_cast<unsigned>(time.wMonth));
                    const auto shift=std::lround(px(8)*reveal);
                    OffsetRect(&label,0,-shift);
                    DrawTextW(dc,clock,-1,&label,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
                    const auto alpha=static_cast<int>(std::lround(100*reveal));
                    const auto details=blend(floating?color:bar,ink,alpha);
                    SetTextColor(dc,details);
                    OffsetRect(&label,0,px(16));
                    if(alpha){
                        const auto saved=SaveDC(dc);
                        IntersectClipRect(dc,pill.left,pill.top,pill.right,pill.bottom);
                        DrawTextW(dc,date,-1,&label,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
                        RestoreDC(dc,saved);
                    }
                    const auto icon_space=label.left-r.left-slide;
                    const int icons=std::clamp<int>(icon_space/px(23),0,3);
                    const int start=r.left+slide+(icon_space-(icons-1)*px(22))/2;
                    const auto clip=SaveDC(dc);
                    IntersectClipRect(dc,pill.left+px(2),pill.top,label.left,pill.bottom);
                    if(icons){
                        for(int j=0;j<3;++j){
                            const auto x=start+px(4*j-5);
                            fill(dc,{x,y+px(1-j*3),x+px(2),y+px(5)},details);
                        }
                    }
                    if(icons>=2){
                        const int x=start+px(22);
                        fill(dc,{x-px(6),y-px(2),x-px(2),y+px(2)},details);
                        for(int j=0;j<4;++j){
                            fill(dc,{x+px(j-3),y-px(2+j),x+px(j-2),y+px(2+j)},details);
                        }
                        fill(dc,{x+px(3),y-px(2),x+px(4),y+px(2)},details);
                    }
                    if(icons>=3){
                        const int x=start+px(44);
                        stroke(dc,{x-px(7),y-px(4),x+px(6),y+px(4)},px(2),details,px(1));
                        fill(dc,{x-px(5),y-px(2),x+px(2),y+px(2)},details);
                        fill(dc,{x+px(6),y-px(2),x+px(7),y+px(2)},details);
                    }
                    RestoreDC(dc,clip);
                    SetTextColor(dc,ink);
                }
            }
            if(compression)RestoreDC(dc,compression);
            if(!hide || hidden<.1 || !b.thickness || !b.alpha || (b.hide!=islands::separate && i!=1))continue;
            const int mid=b.hide==islands::separate?cx:width/2;
            const int half=std::min<int>(b.hide==islands::separate?block/2:width/2,px(b.length)/2);
            RECT handle{mid-half,height-px(4+b.thickness),mid+half,height-px(4)};
            if(sliding){
                const int x=i?width-px(4+b.thickness):px(4);
                handle={x,height/2-px(17),x+px(b.thickness),height/2+px(17)};
            }
            const auto line=blend(base,islands::strip_color(b.color,dark),b.alpha);
            rounded(dc,handle,px(b.thickness),line,line);
            if((!i || b.hide!=islands::separate) && b.progress){
                auto part=handle;if(sliding)part.bottom=height/2;else part.right=mid;
                rounded(dc,part,px(b.thickness),palette.accent,palette.accent);
            }
        }
        if(b.devices && fade<.35){
            const auto& levels=device_monitor.levels;
            const auto end=preview_bounds[2].left+tray_offset-std::lround(px(floating?3:0)*(1-reveal)+px(10)*reveal);
            const auto gap=end-preview_bounds[1].right-px(12);
            const auto count=islands::peripherals::fit(levels,static_cast<double>(gap)*96/dpi);
            for(std::size_t i=0;i<count;++i){
                const auto x=end-px(62)*static_cast<int>(i+1);
                RECT rect{x,height/2-px(13),x+px(59),height/2+px(13)};
                const auto tint=floating?bar:blend(bar,ink,dark?10:7);
                if(current.battery_background)rounded(dc,rect,px(13),tint,tint);
                SetTextColor(dc,ink);
                auto icon_rect=rect;icon_rect.right=x+px(24);
                SelectObject(dc,symbols);
                DrawTextW(dc,islands::peripherals::glyph(levels[i].kind),-1,&icon_rect,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
                SelectObject(dc,font);rect.left=icon_rect.right-px(2);rect.right-=px(4);
                const auto label=std::to_wstring(levels[i].percent)+L"%";
                DrawTextW(dc,label.c_str(),-1,&rect,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
            }
        }
        if(keyboard_focus(demo))stroke(dc,draw.rcItem,px(9),palette.accent,px(2));
        SelectObject(dc,old);BitBlt(draw.hDC,0,0,width,height,dc,0,0,SRCCOPY);
        SelectObject(dc,old_bitmap);DeleteObject(bitmap);DeleteDC(dc);
    }
    POINT drag_start{};
    bool moved=false;
    static LRESULT CALLBACK preview_proc(HWND target,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
        auto& app=*reinterpret_cast<App*>(data);
        if(msg==WM_NCDESTROY)RemoveWindowSubclass(target,preview_proc,id);
        const POINT p{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
        if(msg==WM_MOUSEMOVE || msg==WM_MOUSELEAVE){
            if(msg==WM_MOUSEMOVE){
                TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,target,0};TrackMouseEvent(&tracking);
            }
            app.preview_pointer=msg==WM_MOUSEMOVE?p:POINT{-1,-1};
            if(app.page==6 && (app.settings.behavior.magnet || app.settings.behavior.glint))
                InvalidateRect(target,nullptr,FALSE);
            auto clock=app.preview_bounds[2];
            if(!app.preview_gate.visible)clock.left=std::max(clock.left,clock.right-app.px(static_cast<int>(islands::motion::time_width)));
            const bool hot=msg==WM_MOUSEMOVE && PtInRect(&clock,p);
            if(!hot)app.preview_tapped=false;
            if(hot!=app.preview_hover){app.preview_hover=hot;InvalidateRect(target,nullptr,FALSE);}
        }
        if(msg==WM_LBUTTONDOWN && islands::appearance(app.settings,nullptr).mode==islands::AppearanceMode::islands){
            for(int i=0;i<3;++i)if(PtInRect(&app.preview_bounds[i],p)){
                app.drag_index=i;app.drag_start=p;app.moved=false;SetCapture(target);return 0;
            }
        }else if(msg==WM_MOUSEMOVE && app.drag_index>=0){
            if(std::abs(p.x-app.drag_start.x)<app.px(3) && !app.moved)return 0;
            app.moved=true;
            RECT box{};GetClientRect(target,&box);auto& b=app.settings.behavior;
            const double block=box.right/4.,pad=app.px(6),gap=app.px(3);
            const auto center=app.preview_bounds[1];
            const auto percent=[](double n){return static_cast<unsigned>(std::clamp(n,0.,100.));};
            if(app.drag_index==0)b.left=percent(100*(p.x-block/2-pad)/std::max(1.,center.left-block-pad-gap));
            if(app.drag_index==1)b.center=percent(50+(p.x-box.right*.5)*480/box.right);
            if(app.drag_index==2)b.right=percent(100*(box.right-block/2-pad-p.x)/std::max(1.,box.right-center.right-block-pad-gap));
            InvalidateRect(target,nullptr,FALSE);SetTimer(app.window,apply_timer,45,nullptr);return 0;
        }else if((msg==WM_LBUTTONUP || msg==WM_CAPTURECHANGED) && app.drag_index>=0){
            const bool tap=app.drag_index==2 && !app.moved && msg==WM_LBUTTONUP &&
                islands::edge_clock(islands::appearance(app.settings,nullptr).behavior);
            app.drag_index=-1;if(GetCapture()==target)ReleaseCapture();
            if(tap){app.preview_tapped=true;InvalidateRect(target,nullptr,FALSE);return 0;}
            if(app.moved)app.settings_changed();else app.animate_preview();return 0;
        }
        return DefSubclassProc(target,msg,wp,lp);
    }
