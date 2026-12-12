#pragma once
#include "behavior.hpp"
#include <winrt/Windows.UI.Xaml.Media.Animation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <optional>

namespace islands::motion {
namespace xm=winrt::Windows::UI::Xaml;
namespace xa=xm::Media::Animation;

// A storyboard temporarily owns a dependency property. Stopping it exposes
// the original Explorer binding, including changes made while it was hidden.
inline xa::Storyboard hold(xm::DependencyObject target,const wchar_t* name,winrt::Windows::Foundation::IInspectable value){
    xa::DiscreteObjectKeyFrame key;key.KeyTime(xa::KeyTimeHelper::FromTimeSpan({}));key.Value(value);
    xa::ObjectAnimationUsingKeyFrames frames;frames.KeyFrames().Append(key);
    frames.Duration(xm::DurationHelper::Forever());
    xa::Storyboard::SetTarget(frames,target);xa::Storyboard::SetTargetProperty(frames,name);
    xa::Storyboard story;story.Children().Append(frames);story.Begin();return story;
}
struct Bounds {double x=0,width=0;double mid()const{return x+width*.5;}};
struct Layer {
    xm::FrameworkElement element{nullptr};
    xa::Storyboard hit{nullptr},move{nullptr},override_transform{nullptr};
    xm::Media::CompositeTransform transform{nullptr};
    double opacity=1;
    void attach(xm::FrameworkElement target){
        element=target;opacity=target.Opacity();
        transform=xm::Media::CompositeTransform{};
        xm::Media::TransformGroup group;
        if(auto prior=target.RenderTransform()){
            const auto o=prior.TransformPoint({0,0}),x=prior.TransformPoint({1,0}),y=prior.TransformPoint({0,1});
            if(o.X!=0 || o.Y!=0 || x.X!=1 || x.Y!=0 || y.X!=0 || y.Y!=1){
                xm::Media::MatrixTransform copy;
                copy.Matrix({x.X-o.X,x.Y-o.Y,y.X-o.X,y.Y-o.Y,o.X,o.Y});group.Children().Append(copy);
            }
        }
        group.Children().Append(transform);
        override_transform=hold(target,L"RenderTransform",group);
    }
    void show(bool value,Number style,Number duration,double pivot,double height,double shift,Number stagger=0){
        if(!element)return;
        if(!value && !hit && element.IsHitTestVisible())hit=hold(element,L"IsHitTestVisible",winrt::box_value(false));
        if(value && hit){hit.Stop();hit=nullptr;}
        const auto alpha=element.Opacity(),y=transform.TranslateY(),sx=transform.ScaleX(),sy=transform.ScaleY();
        if(move)move.Stop();move=xa::Storyboard{};
        transform.CenterX(pivot);transform.CenterY(height);
        const auto add=[&](xm::DependencyObject target,const wchar_t* property,double from,double to){
            xa::DoubleAnimationUsingKeyFrames frames;frames.EnableDependentAnimation(true);
            const auto at=[&](Number ms,double n){
                xa::EasingDoubleKeyFrame key;
                key.KeyTime(xa::KeyTimeHelper::FromTimeSpan(std::chrono::milliseconds(ms)));
                key.Value(n);xa::CubicEase ease;ease.EasingMode(xa::EasingMode::EaseOut);key.EasingFunction(ease);
                frames.KeyFrames().Append(key);
            };
            if(duration){at(0,from);if(stagger)at(stagger,from);}
            at(stagger+duration,to);
            xa::Storyboard::SetTarget(frames,target);xa::Storyboard::SetTargetProperty(frames,property);
            move.Children().Append(frames);
        };
        transform.TranslateX(shift);
        add(element,L"Opacity",stagger?0:alpha,value?opacity:0.);
        add(transform,L"TranslateY",stagger?height*.6:y,value || style==2?0.:style==1?3.:height);
        add(transform,L"ScaleX",sx,value || style!=1?1.:.34);
        add(transform,L"ScaleY",sy,value || style!=1?1.:.05);
        move.Begin();
    }
    void clear()noexcept{
        try{if(hit)hit.Stop();if(move)move.Stop();if(override_transform)override_transform.Stop();}catch(...){}
        element=nullptr;hit=nullptr;move=nullptr;override_transform=nullptr;transform=nullptr;
    }
};
struct Group {
    Layer content,background;
    Gate gate;
    Bounds bounds;
    std::optional<bool> target;
    double shift=0,applied_shift=0;
    void reset()noexcept{content.clear();background.clear();gate={};target.reset();shift=applied_shift=0;}
    void set(bool visible,const Behavior& b,double height,bool animate,unsigned index){
        if(visible==target && shift==applied_shift)return;
        const auto stagger=!target && b.intro && animate && b.duration?1+index*55:0;
        const auto ms=animate?b.duration:0;
        if(!content.element)return;
        const auto center=content.element.ActualWidth()/2;
        content.show(visible,b.motion,ms,index?center:bounds.mid(),height,shift,stagger);
        background.show(visible,b.motion,ms,bounds.mid()-shift,height,shift,stagger);
        target=visible;applied_shift=shift;
    }
};
}
