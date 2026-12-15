#pragma once
#include "panel_layout.hpp"
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>

namespace islands::motion {
namespace tray_comp=winrt::Windows::UI::Composition;
namespace tray_xaml=winrt::Windows::UI::Xaml;
namespace tray_anim=tray_xaml::Media::Animation;
using TrayPreview=winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;

inline auto tray_expression(const tray_comp::CompositionPropertySet& state,const wchar_t* text){
    auto expression=state.Compositor().CreateExpressionAnimation(text);
    expression.SetReferenceParameter(L"motion",state);
    return expression;
}

// The shared compositor scalar drives the tray edge, clock lift and devices.
// XAML owns the opacity of its backing visuals and can rewrite it on layout.
// Hold both opacities together at the dependency-property level instead.
class TrayMotion {
    tray_xaml::FrameworkElement tray_{nullptr},clock_{nullptr};
    tray_anim::Storyboard fade_{nullptr};
    tray_comp::Visual mask_{nullptr};
    tray_comp::InsetClip clip_{nullptr};
    tray_comp::CompositionPropertySet state_{nullptr};
    TrayTiming timing_;
    float extent_=-1;

    void fade(bool open,Number duration){
        const TrayOpacity current{tray_.Opacity(),clock_.Opacity()};
        const auto base=tray_.GetAnimationBaseValue(tray_xaml::UIElement::OpacityProperty());
        const double native_alpha=winrt::unbox_value_or<double>(base,1.);
        if(fade_)fade_.Stop();
        fade_=tray_anim::Storyboard{};
        const auto track=[&](const tray_xaml::FrameworkElement& target){
            tray_anim::DoubleAnimationUsingKeyFrames animation;
            tray_anim::Storyboard::SetTarget(animation,target);
            tray_anim::Storyboard::SetTargetProperty(animation,L"Opacity");
            fade_.Children().Append(animation);
            return animation.KeyFrames();
        };
        const auto native=track(tray_),compact=track(clock_);
        tray_fade(open,masked(),duration,native_alpha,current,[&](double ms,TrayOpacity alpha){
            using Span=winrt::Windows::Foundation::TimeSpan;
            const auto time=tray_anim::KeyTimeHelper::FromTimeSpan(
                std::chrono::round<Span>(std::chrono::duration<double,std::milli>(ms)));
            const auto key=[&](double value){
                tray_anim::LinearDoubleKeyFrame frame;
                frame.KeyTime(time);frame.Value(value);return frame;
            };
            native.Append(key(alpha.native));compact.Append(key(alpha.clock));
        });
        fade_.Begin();
    }
public:
    const auto& state()const{return state_;}
    bool returning(Bounds clock,double x,std::uint64_t now)const{
        return timing_.returning(clock,extent_,x,now);
    }
    bool masked()const{return clip_ && mask_ && mask_.Clip()==clip_;}
    void attach(const winrt::Windows::UI::Xaml::FrameworkElement& tray,
                const winrt::Windows::UI::Xaml::FrameworkElement& clock){
        tray_=tray;clock_=clock;
        mask_=TrayPreview::GetElementVisual(tray);
        const auto compositor=mask_.Compositor();
        state_=compositor.CreatePropertySet();
        state_.InsertScalar(L"Reveal",0);
        state_.InsertScalar(L"Extent",0);
        // Preserve Explorer's clip. Some taskbar versions supply a mask on
        // the frame itself but leave its full-width content unmasked.
        using Tree=winrt::Windows::UI::Xaml::Media::VisualTreeHelper;
        if(mask_.Clip() && Tree::GetChildrenCount(tray)==1){
            const auto child=Tree::GetChild(tray,0).try_as<winrt::Windows::UI::Xaml::FrameworkElement>();
            if(child && child.Name()==L"SystemTrayFrameGrid" && std::abs(child.ActualWidth()-tray.ActualWidth())<1.)
                mask_=TrayPreview::GetElementVisual(child);
        }
        if(!mask_.Clip()){
            clip_=compositor.CreateInsetClip();
            // Extent only measures the island's travel. At rest mask the
            // entire native visual, including the space under the small clock.
            auto inset=tray_expression(state_,
                L"Max(frame.Size.X * (1 - 3 * motion.Reveal), motion.Extent * (1 - motion.Reveal))");
            inset.SetReferenceParameter(L"frame",mask_);
            clip_.StartAnimation(L"LeftInset",inset);
            mask_.Clip(clip_);
        }
        fade(false,0);
        TrayPreview::SetIsTranslationEnabled(clock,true);
        TrayPreview::GetElementVisual(clock).Properties().StartAnimation(L"Translation",tray_expression(state_,
            L"Vector3(0, -7 * Min(1, motion.Reveal * 1.5), 0)"));
    }
    void update(bool open,double extent,Number period,std::uint64_t now){
        const float span=static_cast<float>(std::max(0.,extent));
        if(std::abs(span-extent_)>.05f){extent_=span;state_.InsertScalar(L"Extent",span);}
        if(!timing_.update(open,tray_duration(period,extent),now))return;
        fade(open,timing_.duration);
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
    void clear()noexcept{
        try{if(masked())mask_.Clip(nullptr);}catch(...){}
        try{if(fade_)fade_.Stop();}catch(...){}
        fade_=nullptr;
        try{
            if(state_)state_.StopAnimation(L"Reveal");
            if(clip_)clip_.StopAnimation(L"LeftInset");
            if(clock_){
                TrayPreview::GetElementVisual(clock_).Properties().StopAnimation(L"Translation");
                TrayPreview::SetIsTranslationEnabled(clock_,false);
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
