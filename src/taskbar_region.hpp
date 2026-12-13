#pragma once
#include "panel_layout.hpp"
#include <windows.h>

namespace islands::motion {
// Transparent XAML still belongs to Explorer's top-level window. Keep only
// the visible islands and indicators in its region, in physical pixels.
struct BarRegion {
    struct Span {
        int left=0,right=0;
        bool operator==(const Span&)const=default;
    };
    int width=0,height=0,bottom=1;
    std::array<Span,6> spans{};
    bool operator==(const BarRegion&)const=default;
    void include(unsigned index,double left,double right,double scale){
        const auto x=[&](double n){return std::clamp(static_cast<int>(std::lround(n*scale)),0,width);};
        spans[index]={x(left),x(right)};
    }
    HRGN make()const noexcept{
        auto region=CreateRectRgn(0,std::max(0,height-bottom),width,height);
        if(!region)return nullptr;
        for(auto [left,right]:spans)if(left<right){
            auto part=CreateRectRgn(left,0,right,height);
            const bool ok=part && CombineRgn(region,region,part,RGN_OR)!=ERROR;
            if(part)DeleteObject(part);
            if(!ok){DeleteObject(region);return nullptr;}
        }
        return region;
    }
};

// Do not take over an existing non-rectangular region or undo another
// program's changes. On replacement the system owns the supplied HRGN.
class TaskbarRegion {
    HWND window_=nullptr;
    HRGN applied_=nullptr;
    BarRegion previous_{};
    bool had_rect_=false,changing_=false;
    std::uint64_t check_at_=0;
    bool matches()const noexcept{
        auto region=CreateRectRgn(0,0,0,0);
        if(!region)return false;
        const bool same=GetWindowRgn(window_,region)!=ERROR && EqualRgn(region,applied_);
        DeleteObject(region);return same;
    }
    void release()noexcept{
        if(applied_)DeleteObject(applied_);
        applied_=nullptr;window_=nullptr;check_at_=0;
    }
public:
    TaskbarRegion()=default;
    TaskbarRegion(const TaskbarRegion&)=delete;
    TaskbarRegion& operator=(const TaskbarRegion&)=delete;
    ~TaskbarRegion(){restore();}
    bool active()const noexcept{return applied_!=nullptr;}
    void restore()noexcept{
        if(!applied_ || changing_)return;
        RECT bounds{};
        if(GetWindowRect(window_,&bounds) && matches()){
            auto original=had_rect_?CreateRectRgn(0,0,bounds.right-bounds.left,bounds.bottom-bounds.top):nullptr;
            changing_=true;
            if(!SetWindowRgn(window_,original,TRUE) && original)DeleteObject(original);
            changing_=false;
        }
        release();
    }
    void update(HWND window,const BarRegion& next,std::uint64_t now)noexcept{
        if(changing_ || !window)return;
        if(applied_ && window_!=window)restore();
        if(applied_ && next==previous_ && now<check_at_)return;
        RECT bounds{};
        DWORD pid=0;
        if(!GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId() ||
           !GetWindowRect(window,&bounds) || next.width!=bounds.right-bounds.left ||
           next.height!=bounds.bottom-bounds.top || next.width<100 || next.height<10){
            restore();return;
        }
        if(applied_ && !matches())release();
        check_at_=now+1000;
        if(applied_ && next==previous_)return;
        if(!applied_){
            auto region=CreateRectRgn(0,0,0,0);
            if(!region)return;
            const int kind=GetWindowRgn(window,region);
            RECT rect{};
            const bool whole=kind==SIMPLEREGION && GetRgnBox(region,&rect)==SIMPLEREGION &&
                !rect.left && !rect.top && rect.right==next.width && rect.bottom==next.height;
            DeleteObject(region);
            if(kind!=ERROR && !whole)return;
            had_rect_=whole;
        }
        auto shape=next.make();
        if(!shape)return;
        auto copy=CreateRectRgn(0,0,0,0);
        if(!copy || CombineRgn(copy,shape,nullptr,RGN_COPY)==ERROR){
            if(copy)DeleteObject(copy);
            DeleteObject(shape);return;
        }
        changing_=true;
        if(SetWindowRgn(window,shape,TRUE)){
            if(applied_)DeleteObject(applied_);
            previous_=next;applied_=copy;window_=window;
        }else{DeleteObject(shape);DeleteObject(copy);}
        changing_=false;
    }
};
}
