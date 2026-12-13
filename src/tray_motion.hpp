#pragma once
#include "panel_layout.hpp"
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Media.h>

namespace islands::motion {
namespace tray_comp=winrt::Windows::UI::Composition;
using TrayPreview=winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;

inline auto tray_expression(const tray_comp::CompositionPropertySet& state,const wchar_t* text){
    auto expression=state.Compositor().CreateExpressionAnimation(text);
    expression.SetReferenceParameter(L"motion",state);
    return expression;
}

// Bind once per taskbar. Only the shared scalar changes on hover, so a busy
// Explorer dispatcher cannot separate the tray edge, clock and device row.
class TrayMotion {
    tray_comp::Visual tray_{nullptr},clock_{nullptr},mask_{nullptr};
    tray_comp::InsetClip clip_{nullptr};
    tray_comp::CompositionPropertySet state_{nullptr};
    TrayTiming timing_;
    float opacity_=1,extent_=-1;
public:
    const auto& state()const{return state_;}
    bool returning(Bounds clock,double x,std::uint64_t now)const{
        return timing_.returning(clock,extent_,x,now);
    }
    bool masked()const{return clip_ && mask_ && mask_.Clip()==clip_;}
    void attach(const winrt::Windows::UI::Xaml::FrameworkElement& tray,
                const winrt::Windows::UI::Xaml::FrameworkElement& clock){
        tray_=TrayPreview::GetElementVisual(tray);
        opacity_=static_cast<float>(tray.Opacity());
        const auto compositor=tray_.Compositor();
        state_=compositor.CreatePropertySet();
        state_.InsertScalar(L"Reveal",0);
        state_.InsertScalar(L"Extent",0);
        state_.InsertScalar(L"Alpha",opacity_);
        // Preserve Explorer's clip. Some taskbar versions supply a mask on
        // the frame itself but leave its full-width content unmasked.
        mask_=tray_;
        using Tree=winrt::Windows::UI::Xaml::Media::VisualTreeHelper;
        if(mask_.Clip() && Tree::GetChildrenCount(tray)==1){
            const auto child=Tree::GetChild(tray,0).try_as<winrt::Windows::UI::Xaml::FrameworkElement>();
            if(child && child.Name()==L"SystemTrayFrameGrid" && std::abs(child.ActualWidth()-tray.ActualWidth())<1.)
                mask_=TrayPreview::GetElementVisual(child);
        }
        if(!mask_.Clip()){
            clip_=compositor.CreateInsetClip();
            clip_.StartAnimation(L"LeftInset",tray_expression(state_,L"motion.Extent * (1 - motion.Reveal)"));
            mask_.Clip(clip_);
        }
        tray_.StartAnimation(L"Opacity",tray_expression(state_,clip_?
            L"motion.Alpha * Min(1, Max(0, (motion.Reveal - 0.16) * 1.85))":
            L"motion.Alpha * Min(1, Max(0, (motion.Reveal - 0.88) * 8.34))"));
        TrayPreview::SetIsTranslationEnabled(clock,true);
        clock_=TrayPreview::GetElementVisual(clock);
        clock_.StartAnimation(L"Opacity",tray_expression(state_,clip_?
            L"Max(0, 1 - motion.Reveal * 1.65)":L"Min(1, (1 - motion.Reveal) * 6)"));
        clock_.Properties().StartAnimation(L"Translation",tray_expression(state_,
            L"Vector3(0, -7 * Min(1, motion.Reveal * 1.5), 0)"));
    }
    void update(bool open,double extent,Number period,std::uint64_t now){
        const float span=static_cast<float>(std::max(0.,extent));
        if(std::abs(span-extent_)>.05f){extent_=span;state_.InsertScalar(L"Extent",span);}
        if(!timing_.update(open,tray_duration(period,extent),now))return;
        const float target=open?1.f:0.f;
        if(!timing_.duration){
            state_.StopAnimation(L"Reveal");state_.InsertScalar(L"Reveal",target);return;
        }
        const auto c=state_.Compositor();
        auto animation=c.CreateScalarKeyFrameAnimation();
        animation.InsertExpressionKeyFrame(0,L"this.StartingValue");
        animation.InsertKeyFrame(1,target,c.CreateCubicBezierEasingFunction({1.f/3,0},{2.f/3,1}));
        animation.Duration(std::chrono::milliseconds(timing_.duration));
        animation.StopBehavior(tray_comp::AnimationStopBehavior::LeaveCurrentValue);
        state_.StartAnimation(L"Reveal",animation);
    }
    void clear(const winrt::Windows::UI::Xaml::FrameworkElement& clock)noexcept{
        try{if(masked())mask_.Clip(nullptr);}catch(...){}
        try{if(tray_){tray_.StopAnimation(L"Opacity");tray_.Opacity(opacity_);}}catch(...){}
        try{
            if(state_)state_.StopAnimation(L"Reveal");
            if(clip_)clip_.StopAnimation(L"LeftInset");
            if(clock_){
                clock_.StopAnimation(L"Opacity");clock_.Opacity(1);
                clock_.Properties().StopAnimation(L"Translation");
                TrayPreview::SetIsTranslationEnabled(clock,false);
            }
        }catch(...){}
        tray_=nullptr;clock_=nullptr;mask_=nullptr;clip_=nullptr;state_=nullptr;timing_={};extent_=-1;
    }
};

struct DeviceMotion {
    tray_comp::Visual visual{nullptr};
    DeviceTrack track;
    void bind(const winrt::Windows::UI::Xaml::FrameworkElement& box,
              const tray_comp::CompositionPropertySet& state,DeviceTrack next){
        if(visual && track==next)return;
        if(!visual){
            TrayPreview::SetIsTranslationEnabled(box,true);
            visual=TrayPreview::GetElementVisual(box);
        }
        track=next;
        auto translate=tray_expression(state,L"Vector3(-travel * motion.Reveal, 0, 0)");
        translate.SetScalarParameter(L"travel",static_cast<float>(track.travel));
        visual.Properties().StartAnimation(L"Translation",translate);
        if(track.limit>1){
            visual.StopAnimation(L"Opacity");visual.Opacity(1);
        }else{
            auto fade=tray_expression(state,L"Min(1, Max(0, (limit - motion.Reveal) * slope))");
            const float limit=std::max(.001f,static_cast<float>(track.limit));
            fade.SetScalarParameter(L"limit",limit);
            fade.SetScalarParameter(L"slope",1/std::min(.22f,limit));
            visual.StartAnimation(L"Opacity",fade);
        }
    }
    void clear(const winrt::Windows::UI::Xaml::FrameworkElement& box)noexcept{
        if(!visual)return;
        try{
            visual.StopAnimation(L"Opacity");visual.Opacity(1);
            visual.Properties().StopAnimation(L"Translation");
            TrayPreview::SetIsTranslationEnabled(box,false);
        }catch(...){}
        visual=nullptr;track={};
    }
};
}
