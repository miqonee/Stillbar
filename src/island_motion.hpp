#pragma once
#include "panel_layout.hpp"
#include "tray_motion.hpp"
#include <winrt/Windows.UI.Xaml.Hosting.h>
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
// These borders belong to Stillbar and never take input. Leave them in the
// tree during fade-out. StartingValue lets the compositor reverse mid-flight.
struct Hint {
    bool shown=false;
    float opacity=1;
    std::uint64_t collapse_at=0;
    void set(const xm::Controls::Border& item,bool show,Number duration,std::uint64_t now,
             float alpha=1,float lift=0){
        if(shown==show && (!show || opacity==alpha)){
            if(!show && collapse_at && (now>=collapse_at || !duration)){
                item.Visibility(xm::Visibility::Collapsed);collapse_at=0;
            }
            return;
        }
        shown=show;opacity=alpha;
        using Preview=xm::Hosting::ElementCompositionPreview;
        if(lift)Preview::SetIsTranslationEnabled(item,true);
        const auto visual=Preview::GetElementVisual(item);
        const winrt::Windows::Foundation::Numerics::float3 destination{0,show?0.f:-lift,0};
        const bool hidden=item.Visibility()==xm::Visibility::Collapsed;
        if(show)item.Visibility(xm::Visibility::Visible);
        collapse_at=show?0:now+duration;
        if(!duration){
            visual.StopAnimation(L"Opacity");visual.Opacity(show?alpha:0.f);
            if(lift){visual.Properties().StopAnimation(L"Translation");visual.Properties().InsertVector3(L"Translation",destination);}
            if(!show)item.Visibility(xm::Visibility::Collapsed);
            collapse_at=0;return;
        }
        const auto c=visual.Compositor();
        auto fade=c.CreateScalarKeyFrameAnimation();
        if(hidden)fade.InsertKeyFrame(0,0);
        else fade.InsertExpressionKeyFrame(0,L"this.StartingValue");
        const auto ease=c.CreateCubicBezierEasingFunction({.2f,0},{.3f,1});
        fade.InsertKeyFrame(1,show?alpha:0.f,ease);
        fade.Duration(std::chrono::milliseconds(duration));
        visual.StartAnimation(L"Opacity",fade);
        if(lift){
            auto slide=c.CreateVector3KeyFrameAnimation();
            if(hidden)slide.InsertKeyFrame(0,{0,-lift,0});
            else slide.InsertExpressionKeyFrame(0,L"this.StartingValue");
            slide.InsertKeyFrame(1,destination,ease);slide.Duration(fade.Duration());
            visual.Properties().StartAnimation(L"Translation",slide);
        }
    }
    void clear(const xm::Controls::Border& item,bool translated=false)noexcept{
        shown=false;collapse_at=0;
        try{
            const auto visual=xm::Hosting::ElementCompositionPreview::GetElementVisual(item);
            visual.StopAnimation(L"Opacity");visual.Opacity(1);
            if(translated){
                visual.Properties().StopAnimation(L"Translation");
                xm::Hosting::ElementCompositionPreview::SetIsTranslationEnabled(item,false);
            }
            item.Visibility(xm::Visibility::Collapsed);
        }catch(...){}
    }
};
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
    void scale(double destination,Number duration){
        const auto initial=transform.ScaleX();
        if(move)move.Stop();
        move=xa::Storyboard{};
        transform.CenterX(element.ActualWidth()/2);transform.CenterY(element.ActualHeight()/2);
        for(const auto axis:{L"ScaleX",L"ScaleY"}){
            xa::DoubleAnimation animation;
            animation.EnableDependentAnimation(true);
            animation.From(initial);animation.To(destination);
            animation.Duration(xm::DurationHelper::FromTimeSpan(std::chrono::milliseconds(duration)));
            xa::CubicEase ease;ease.EasingMode(xa::EasingMode::EaseOut);animation.EasingFunction(ease);
            xa::Storyboard::SetTarget(animation,transform);xa::Storyboard::SetTargetProperty(animation,axis);
            move.Children().Append(animation);
        }
        move.Begin();
    }
    void hit_test(bool value){
        if(!value && !hit && element.IsHitTestVisible())hit=hold(element,L"IsHitTestVisible",winrt::box_value(false));
        if(value && hit){hit.Stop();hit=nullptr;}
    }
    void show(bool value,Number style,Number duration,double pivot,double height,double shift,Number stagger=0,double slide=0,bool fade=true){
        if(!element)return;
        hit_test(value);
        const auto alpha=element.Opacity(),x=transform.TranslateX(),y=transform.TranslateY(),sx=transform.ScaleX(),sy=transform.ScaleY();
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
        if(slide){
            style=2;
            add(transform,L"TranslateX",stagger?shift+slide:x,value?shift:shift+slide);
        }else if(std::abs(shift-x)>.01)add(transform,L"TranslateX",x,shift);
        else transform.TranslateX(shift);
        if(fade)add(element,L"Opacity",stagger?0:alpha,value?opacity:0.);
        add(transform,L"TranslateY",stagger && !slide?height*.6:y,value || style==2?0.:style==1?compressed_drop:height);
        add(transform,L"ScaleX",sx,value || style!=1?1.:compressed_x);
        add(transform,L"ScaleY",sy,value || style!=1?1.:compressed_y);
        move.Begin();
    }
    void clear()noexcept{
        try{if(hit)hit.Stop();if(move)move.Stop();if(override_transform)override_transform.Stop();}catch(...){}
        element=nullptr;hit=nullptr;move=nullptr;override_transform=nullptr;transform=nullptr;
    }
};
struct Group {
    Layer content,background,badges;
    Gate gate;
    Bounds bounds;
    std::optional<bool> target;
    bool folded=false,animated=false;
    Number style=0;
    double shift=0,applied_shift=0,applied_slide=0;
    std::uint64_t moving_until=0;
    void reset()noexcept{
        content.clear();background.clear();badges.clear();gate={};target.reset();folded=false;
        shift=applied_shift=applied_slide=0;moving_until=0;
    }
    void set(bool visible,const Behavior& b,double height,bool animate,unsigned index,bool clock=false,bool compact=false,double slide=0){
        const auto stagger=b.intro && animate && b.duration && (visible || clock)?1+index*85:0;
        if(!stagger && visible==target && std::abs(shift-applied_shift)<.1 && folded==clock &&
           (visible || clock || std::abs(slide-applied_slide)<.1) &&
           (visible || style==b.motion) && (!animated || (animate && b.duration)))return;
        const auto ms=animate && (target || !slide || visible || clock)?b.duration:0;
        if(!content.element)return;
        const auto center=content.element.ActualWidth()/2;
        if(compact){
            if(slide)content.show(visible || clock,b.motion,ms,center,height,shift,stagger,slide,false);
            else content.transform.TranslateX(shift);
            content.hit_test(visible);
        }else content.show(visible,b.motion,ms,index?center:bounds.mid(),height,shift,stagger,slide);
        if(stagger || !target || !((visible || clock) && (*target || folded)) || shift!=applied_shift){
            background.show(visible || clock,b.motion,ms,bounds.mid()-shift,height,shift,stagger,slide);
            if(badges.element)badges.show(visible || clock,b.motion,ms,bounds.mid(),height,0,stagger,slide);
        }
        moving_until=ms?GetTickCount64()+stagger+ms+32:0;
        target=visible;applied_shift=shift;applied_slide=slide;folded=clock;animated=ms!=0;style=b.motion;
    }
};
}
