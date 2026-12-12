    std::array<RECT,3> preview_bounds{};
    ULONGLONG demo_start=0;
    static constexpr UINT preview_timer=7;
    void animate_preview(){
        demo_start=GetTickCount64();SetTimer(window,preview_timer,24,nullptr);
    }
    void draw_preview(const DRAWITEMSTRUCT& draw){
        using namespace islands::modern;
        auto current=islands::appearance(settings,nullptr);const auto& b=current.behavior;
        const long width=draw.rcItem.right,height=draw.rcItem.bottom;
        const auto dc=CreateCompatibleDC(draw.hDC);const auto bitmap=CreateCompatibleBitmap(draw.hDC,width,height);
        const auto old_bitmap=SelectObject(dc,bitmap);
        const auto base=b.theme==islands::wallpaper && wallpaper_rgb?wallpaper_rgb:palette.dark?RGB(35,47,68):RGB(195,218,247);
        const bool dark=b.theme==islands::dark_glass || (b.theme==islands::scheduled?night!=0:palette.dark);
        const auto ink=dark?RGB(245,245,248):RGB(26,29,38);
        const auto style=dark?RGB(31,32,39):RGB(250,251,254);
        fill(dc,draw.rcItem,palette.card);rounded(dc,draw.rcItem,px(9),base,base);
        const long block=width/4,room=width/8;
        const long middle=(width-block)/2+static_cast<long>((static_cast<int>(b.center)-50)*room/60);
        const long left=px(6)+(middle-block-px(9))*b.left/100;
        const long right=width-block-px(6)-(width-2*block-px(9)-middle)*b.right/100;
        const long positions[]{left,middle,right};
        const auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
        double fade=0;
        if(demo_start){
            BOOL animate=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0);
            const double interval=animate && current.animation_ms?std::max(1u,b.duration):1.;
            const double elapsed=static_cast<double>(GetTickCount64()-demo_start);
            fade=std::clamp(std::min(elapsed/interval,(2*interval+1050-elapsed)/interval),0.,1.);
            fade=fade*fade*(3-2*fade);
            if(elapsed>2*interval+1050){demo_start=0;KillTimer(window,preview_timer);}
        }
        const auto badge=[&](int x,int y,int size,COLORREF color){
            rounded(dc,{x-size,y-size,x+size,y+size},px(4),color,color);
        };
        for(unsigned i=0;i<3;++i){
            auto& r=preview_bounds[i];r={positions[i],px(12),positions[i]+block,px(50)};
            const islands::Number rule[]{b.player,b.apps,b.tray};
            const bool hide=b.hide!=islands::stationary && (b.hide!=islands::separate || rule[i]!=islands::pinned);
            const double hidden=hide?fade:0;
            const int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
            const double opacity=current.advanced?current.opacities[i]:current.opacity;
            const auto color=blend(base,style,static_cast<int>(100*opacity*(1-hidden)));
            const int radius=px(static_cast<int>(current.advanced?current.radii[i]:current.radius));
            RECT pill=r;
            if(b.motion==1)InflateRect(&pill,-static_cast<int>(block*hidden*.36),-static_cast<int>(px(17)*hidden));
            if(b.motion!=2)OffsetRect(&pill,0,static_cast<int>(px(29)*hidden));
            if(hidden<1){
                if(b.shadow){auto shadow=pill;OffsetRect(&shadow,0,px(2));rounded(dc,shadow,radius,blend(base,0,b.shadow/2),base);}
                rounded(dc,pill,radius,color,drag_index==static_cast<int>(i)?palette.accent:color);
            }
            if(hidden<.35){
                const int y=(pill.top+pill.bottom)/2;
                if(!i){
                    int x=b.mini?cx:pill.left+px(19);
                    badge(x,y,px(12),RGB(63,81,163));
                    const COLORREF hues[]{RGB(71,224,218),RGB(250,195,109),RGB(249,137,160)};
                    for(int j=-1;j<=1;++j){
                        int span=px(7-std::abs(j)*3);
                        fill(dc,{x+px(j*5)-px(1),y-span,x+px(j*5)+px(1),y+span},hues[j+1]);
                    }
                    if(!b.mini){
                        auto label=pill;label.left+=px(37);label.right-=px(20);
                        DrawTextW(dc,L"Sunset",-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
                        fill(dc,{pill.right-px(16),y-px(5),pill.right-px(14),y+px(5)},ink);
                        fill(dc,{pill.right-px(11),y-px(5),pill.right-px(9),y+px(5)},ink);
                    }
                }else if(i==1){
                    const int step=std::min<int>(block/5,px(26));
                    const COLORREF hues[]{RGB(21,130,242),RGB(245,170,52),RGB(19,171,160),RGB(124,99,220)};
                    for(int k=0;k<4;++k){
                        const int x=cx+(2*k-3)*step/2;
                        badge(x,y,step*34/100,hues[k]);
                        if(k==0){fill(dc,{x-1,y-step/2,x+1,y+step/2},color);fill(dc,{x-step/2,y-1,x+step/2,y+1},color);}
                        if(k==1)fill(dc,{x-step/4,y-step/8,x+step/4,y+step/12},RGB(255,223,146));
                        if(k==2)badge(x,y,px(3),color);
                        if(k==3)fill(dc,{x-1,y-px(4),x+1,y+px(4)},RGB(255,255,255));
                    }
                }else{
                    auto label=pill;label.left+=px(19);DrawTextW(dc,L"18:42",-1,&label,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
                    for(int j=0;j<3;++j){int x=cx-px(31)+px(4*j);fill(dc,{x,y+px(1-j*3),x+px(2),y+px(5)},ink);}
                }
            }
            if(!hide || !b.thickness || !b.alpha || (b.hide!=islands::separate && i!=1))continue;
            const int mid=b.hide==islands::separate?cx:width/2;
            const int half=std::min<int>(b.hide==islands::separate?block/2:width/2,px(b.length)/2);
            const RECT handle{mid-half,cy+px(26),mid+half,cy+px(26+b.thickness)};
            const auto line=blend(base,islands::strip_color(b.color,dark),b.alpha);
            rounded(dc,handle,px(b.thickness),line,line);
            if((!i || b.hide!=islands::separate) && b.progress){
                auto part=handle;part.right=mid;rounded(dc,part,px(b.thickness),palette.accent,palette.accent);
            }
        }
        SelectObject(dc,old);BitBlt(draw.hDC,0,0,width,height,dc,0,0,SRCCOPY);
        SelectObject(dc,old_bitmap);DeleteObject(bitmap);DeleteDC(dc);
    }
    POINT drag_start{};
    bool moved=false;
    static LRESULT CALLBACK preview_proc(HWND target,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
        auto& app=*reinterpret_cast<App*>(data);
        if(msg==WM_NCDESTROY)RemoveWindowSubclass(target,preview_proc,id);
        const POINT p{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
        if(msg==WM_LBUTTONDOWN){
            for(int i=0;i<3;++i)if(PtInRect(&app.preview_bounds[i],p)){
                app.drag_index=i;app.drag_start=p;app.moved=false;SetCapture(target);return 0;
            }
        }else if(msg==WM_MOUSEMOVE && app.drag_index>=0){
            if(std::abs(p.x-app.drag_start.x)<app.px(3) && !app.moved)return 0;
            app.moved=true;
            app.settings.mode=islands::AppearanceMode::islands;SendMessageW(app.mode,CB_SETCURSEL,1,0);
            RECT box{};GetClientRect(target,&box);auto& b=app.settings.behavior;
            const double block=box.right/4.,pad=app.px(6),gap=app.px(3);
            const auto center=app.preview_bounds[1];
            const auto percent=[](double n){return static_cast<unsigned>(std::clamp(n,0.,100.));};
            if(app.drag_index==0)b.left=percent(100*(p.x-block/2-pad)/std::max(1.,center.left-block-pad-gap));
            if(app.drag_index==1)b.center=percent(50+(p.x-box.right*.5)*480/box.right);
            if(app.drag_index==2)b.right=percent(100*(box.right-block/2-pad-p.x)/std::max(1.,box.right-center.right-block-pad-gap));
            InvalidateRect(target,nullptr,FALSE);SetTimer(app.window,apply_timer,45,nullptr);return 0;
        }else if((msg==WM_LBUTTONUP || msg==WM_CAPTURECHANGED) && app.drag_index>=0){
            app.drag_index=-1;if(GetCapture()==target)ReleaseCapture();
            if(app.moved)app.settings_changed();else app.animate_preview();return 0;
        }
        return DefSubclassProc(target,msg,wp,lp);
    }
