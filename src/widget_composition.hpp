#pragma once
#include "widget_light.hpp"
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.ViewManagement.h>

namespace islands::motion {
namespace light_comp=winrt::Windows::UI::Composition;
class WidgetLight {
    using Preview=winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;
    using Color=winrt::Windows::UI::Color;
    using Host=winrt::Windows::UI::Xaml::Controls::Border;
    using Gradient=light_comp::CompositionRadialGradientBrush;
    Host host_{nullptr};
    light_comp::ContainerVisual island_{nullptr};
    light_comp::ContainerVisual root_{nullptr},dust_{nullptr};
    light_comp::SpriteVisual glow_{nullptr};
    Gradient wash_{nullptr},point_{nullptr};
    std::vector<light_comp::AnimationController> tracks_;
    struct Stop {light_comp::CompositionColorGradientStop value;std::uint8_t alpha;int highlight;};
    std::vector<Stop> stops_;
    Color color_{};
    bool dark_=false,edge_=false,playing_=false;
    float width_=0,height_=0;
    HRESULT error_=S_OK;

    void create(const Host& host,const light_comp::ContainerVisual& island){
        host_=host;
        island_=island;
        if(!island_)host_.Visibility(winrt::Windows::UI::Xaml::Visibility::Visible);
        const auto c=Preview::GetElementVisual(host_).Compositor();
        root_=c.CreateContainerVisual();root_.Clip(c.CreateInsetClip());
        glow_=c.CreateSpriteVisual();wash_=c.CreateRadialGradientBrush();
        point_=c.CreateRadialGradientBrush();
        const auto stop=[&](const Gradient& brush,float offset,std::uint8_t alpha,int highlight=0){
            auto value=c.CreateColorGradientStop(offset,{0,0,0,0});
            brush.ColorStops().Append(value);stops_.push_back({value,alpha,highlight});
        };
        stop(wash_,0,144);stop(wash_,.20f,100);stop(wash_,.47f,50);
        stop(wash_,.76f,15);stop(wash_,1,0);
        stop(point_,0,255,63);stop(point_,.23f,247,31);
        stop(point_,.40f,111,8);stop(point_,.70f,34);stop(point_,1,0);
        glow_.Brush(wash_);root_.Children().InsertAtTop(glow_);
        if(island_)island_.Children().InsertAtTop(root_);
        else Preview::SetElementChildVisual(host_,root_);
    }
    void tint(Color accent,bool dark,bool animate){
        const bool change=animate && color_.A;
        for(const auto& stop:stops_){
            const auto channel=[&](int k){
                const int level=dark?stop.highlight:stop.highlight*2/3;
                return static_cast<std::uint8_t>(k+(255-k)*level/100);
            };
            const Color next{stop.alpha,channel(accent.R),channel(accent.G),channel(accent.B)};
            if(change){
                const auto fade=root_.Compositor().CreateColorKeyFrameAnimation();
                fade.InsertExpressionKeyFrame(0,L"this.StartingValue");fade.InsertKeyFrame(1,next);
                fade.Duration(std::chrono::milliseconds(420));
                stop.value.StartAnimation(L"Color",fade);
            }else stop.value.Color(next);
        }
        color_=accent;dark_=dark;
    }
    void start_particles(){
        using namespace light_comp;
        const auto c=root_.Compositor();const auto linear=c.CreateLinearEasingFunction();
        dust_=c.CreateContainerVisual();dust_.Opacity(0);root_.Children().InsertAtTop(dust_);
        dust_.Size({width_,height_});
        tracks_.reserve(2*spark_count);
        for(unsigned i=0;i<spark_count;++i){
            const auto s=spark(i);
            const auto dot=c.CreateSpriteVisual();dot.Brush(point_);
            const float diameter=s.diameter*(island_?.86f:1.f);
            dot.Size({diameter,diameter});dot.AnchorPoint({.5f,.5f});
            dust_.Children().InsertAtTop(dot);
            auto drift=c.CreateVector3KeyFrameAnimation();auto fade=c.CreateScalarKeyFrameAnimation();
            for(int k=0;k<=16;++k){
                const float t=k/16.f;
                drift.InsertKeyFrame(t,{island_?.06f+.92f*s.x(t):s.x(t),island_?.93f*s.y(t):s.y(t),0},linear);
                fade.InsertKeyFrame(t,s.opacity(t),linear);
            }
            const auto run=[&](const wchar_t* property,const KeyFrameAnimation& animation){
                animation.Duration(std::chrono::milliseconds(s.period_ms));
                animation.IterationBehavior(AnimationIterationBehavior::Forever);
                dot.StartAnimation(property,animation);
                const auto controller=dot.TryGetAnimationController(property);
                if(!controller)winrt::throw_hresult(E_NOINTERFACE);
                controller.Progress(s.phase);tracks_.push_back(controller);
            };
            // Animate normalized positions so a folded player keeps round particles.
            run(L"RelativeOffsetAdjustment",drift);run(L"Opacity",fade);
        }
    }
    void stop_particles(){
        tracks_.clear();playing_=false;
        if(dust_){
            dust_.Children().RemoveAll();root_.Children().Remove(dust_);dust_=nullptr;
        }
    }
    void playback(bool playing){
        if(!dust_ && playing)start_particles();
        if(!dust_ || playing==playing_)return;
        for(const auto& controller:tracks_){
            if(playing)controller.Resume();else controller.Pause();
        }
        auto fade=root_.Compositor().CreateScalarKeyFrameAnimation();
        fade.InsertExpressionKeyFrame(0,L"this.StartingValue");fade.InsertKeyFrame(1,playing?1.f:0.f);
        fade.Duration(std::chrono::milliseconds(playing?280:420));
        dust_.StartAnimation(L"Opacity",fade);playing_=playing;
    }
public:
    void update(const Host& host,WidgetEffect mode,Color accent,bool dark,bool animate,bool playing,
                bool edge,double width,double height,const light_comp::ContainerVisual& island) noexcept {
        if(mode==widget_off || width<1 || height<1){if(root_)close();return;}
        if(island_!=island)close();
        if(FAILED(error_))return;
        try{
            const bool initial=!root_;
            if(initial){
                if(winrt::Windows::UI::ViewManagement::AccessibilitySettings{}.HighContrast())return;
                create(host,island);
            }
            if(initial || edge_!=edge){
                edge_=edge;
                wash_.EllipseCenter({island_?.13f:edge?.018f:.5f,island_?.84f:.96f});
                wash_.EllipseRadius({island_?.87f:edge?.98f:.5f,island_?1.24f:1.49f});
            }
            if(std::abs(width-width_)>.1 || std::abs(height-height_)>.1){
                width_=static_cast<float>(width);height_=static_cast<float>(height);
                root_.Size({width_,height_});glow_.Size({width_,height_});
                if(dust_)dust_.Size({width_,height_});
            }
            if(color_!=accent || dark_!=dark)tint(accent,dark,animate);
            if(mode==widget_particles)playback(playing);
            else if(dust_)stop_particles();
        }catch(...){error_=winrt::to_hresult();close();}
    }
    std::wstring describe()const{
        return L" widget_light="+std::to_wstring(root_?1:0)+L" island_light="+std::to_wstring(island_?1:0)+L" particles="+std::to_wstring(playing_?tracks_.size()/2:0)+
               L" light_error="+std::to_wstring(static_cast<std::uint32_t>(error_));
    }
    void close() noexcept {
        if(!host_)return;
        try{host_.Visibility(winrt::Windows::UI::Xaml::Visibility::Collapsed);}catch(...){}
        try{if(root_)root_.Children().RemoveAll();}catch(...){}
        try{if(island_)island_.Children().Remove(root_);else Preview::SetElementChildVisual(host_,nullptr);}catch(...){}
        try{if(dust_)dust_.Children().RemoveAll();}catch(...){}
        stops_.clear();tracks_.clear();wash_=point_=nullptr;glow_=nullptr;dust_=root_=nullptr;island_=nullptr;host_=nullptr;
        color_={};width_=height_=0;playing_=false;
    }
};
}
