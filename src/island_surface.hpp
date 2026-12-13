#pragma once
#include "spring.hpp"
#include "tray_motion.hpp"
#include "backdrop_blur.hpp"
#include "island_effects.hpp"
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <string>

namespace islands::motion {
namespace surface_composition=winrt::Windows::UI::Composition;
namespace surface_xaml=winrt::Windows::UI::Xaml;
class IslandSurface {
    surface_xaml::Controls::Border border_{nullptr};
    surface_composition::Visual visual_{nullptr};
    surface_composition::CompositionRoundedRectangleGeometry geometry_{nullptr};
    surface_composition::ShapeVisual outline_{nullptr};
    surface_composition::SpriteVisual tint_{nullptr};
    surface_composition::ContainerVisual layers_{nullptr},light_{nullptr};
    surface_composition::CompositionColorBrush stroke_{nullptr},color_brush_{nullptr};
    winrt::Windows::UI::Color last_color_{};
    surface_composition::CompositionEffectBrush blur_brush_{nullptr};
    surface_xaml::Media::Brush blur_paint_{nullptr};
    Spring width_,anchor_motion_;
    bool moving_=false;
    bool following_clock_=false;
    IslandEffects effects_;
    double anchor_=0,alignment_=0,frame_width_=-1,height_=-1,top_=-1,radius_=12;
    std::uint64_t changes_=0;

    void stop() noexcept {
        try{if(geometry_){geometry_.StopAnimation(L"Size");geometry_.StopAnimation(L"Offset");}}catch(...){}
    }
public:
    void shade(const surface_xaml::Controls::Border& host,Number depth){
        effects_.shade(host,geometry_,depth);
    }
    void highlight(bool light,double x,bool dark,Number duration,Number level=effect_standard){
        effects_.highlight(layers_,outline_,light,x,dark,duration,level);
    }
    const IslandEffects& effects()const{return effects_;}
    explicit IslandSurface(surface_xaml::Controls::Border border):border_(border) {
        using Preview=surface_xaml::Hosting::ElementCompositionPreview;
        visual_=Preview::GetElementVisual(border_);const auto compositor=visual_.Compositor();
        geometry_=compositor.CreateRoundedRectangleGeometry();
        visual_.Clip(compositor.CreateGeometricClip(geometry_));
        outline_=compositor.CreateShapeVisual();stroke_=compositor.CreateColorBrush();
        const auto shape=compositor.CreateSpriteShape(geometry_);shape.StrokeBrush(stroke_);shape.StrokeThickness(2);
        outline_.Shapes().Append(shape);
        layers_=compositor.CreateContainerVisual();tint_=compositor.CreateSpriteVisual();
        layers_.Children().InsertAtTop(tint_);layers_.Children().InsertAtTop(outline_);Preview::SetElementChildVisual(border_,layers_);
        border_.BorderThickness({0,0,0,0});border_.CornerRadius({0,0,0,0});
    }
    // Keep artwork behind the outline and controls. The same animated clip
    // that bounds the island also bounds the light during hover and resize.
    surface_composition::ContainerVisual light_layer(){
        if(!light_){
            light_=visual_.Compositor().CreateContainerVisual();
            layers_.Children().InsertBelow(light_,outline_);
        }
        return light_;
    }
    void material(winrt::Windows::UI::Color color,double opacity,float blur,bool animate=false) {
        if(blur>0 && winrt::Windows::UI::ViewManagement::UISettings{}.AdvancedEffectsEnabled()){
            if(!blur_brush_){blur_brush_=make_backdrop_blur(visual_.Compositor(),blur);blur_paint_=winrt::make<BackdropPaint>(blur_brush_);}
            blur_brush_.Properties().InsertScalar(L"Blur.StandardDeviation",blur);blur_paint_.Opacity(blur_strength(blur));border_.Background(blur_paint_);
        }else border_.Background(nullptr);
        color.A=255;tint_.Opacity(static_cast<float>(opacity));
        if(!color_brush_){
            color_brush_=visual_.Compositor().CreateColorBrush(color);tint_.Brush(color_brush_);
        }else if(color!=last_color_ && animate){
            const auto fade=visual_.Compositor().CreateColorKeyFrameAnimation();
            fade.InsertExpressionKeyFrame(0,L"this.StartingValue");fade.InsertKeyFrame(1,color);
            fade.Duration(std::chrono::milliseconds(320));fade.StopBehavior(surface_composition::AnimationStopBehavior::SetToFinalValue);
            color_brush_.StartAnimation(L"Color",fade);
        }else if(!animate)color_brush_.Color(color);
        last_color_=color;
    }
    void style(double radius,winrt::Windows::UI::Color color,double opacity) {
        radius_=radius;
        const float rounded=static_cast<float>(std::min(radius_,height_>0?height_/2:radius_));geometry_.CornerRadius({rounded,rounded});
        color.A=static_cast<std::uint8_t>(std::round(color.A*std::clamp(opacity,0.,1.)));stroke_.Color(color);
        border_.BorderThickness({0,0,0,0});border_.CornerRadius({0,0,0,0});
    }
    void place(double frame_width,double anchor,double alignment,double top,double width,double height,
               std::uint32_t period_ms,bool animate,Clock::time_point now) {
        const bool resized=std::abs(frame_width-frame_width_)>.2 || std::abs(height-height_)>.2 || std::abs(top-top_)>.2;
        const bool initialized=width_.initialized() && !resized && std::abs(alignment-alignment_)<.001;
        const bool unchanged=initialized && std::abs(width-width_.target())<.05 && std::abs(anchor-anchor_)<.05;
        if(unchanged && (animate || width_.settled(now) || !moving_))return;
        const double period=std::max(80u,period_ms)/1000.;
        if(resized){
            border_.Width(frame_width);border_.Height(height);surface_xaml::Controls::Canvas::SetLeft(border_,0);surface_xaml::Controls::Canvas::SetTop(border_,top);
            outline_.Size({static_cast<float>(frame_width),static_cast<float>(height)});
            tint_.Size(outline_.Size());
            frame_width_=frame_width;height_=height;top_=top;
            const float rounded=static_cast<float>(std::min(radius_,height/2));geometry_.CornerRadius({rounded,rounded});
        }
        anchor_=anchor;alignment_=alignment;
        if(!initialized || !animate){width_.reset(width,width,0,period,now);anchor_motion_.reset(anchor,anchor,0,period,now);}
        else{width_.retarget(width,period,now);anchor_motion_.retarget(anchor,period,now);}
        stop();geometry_.Size({static_cast<float>(width),static_cast<float>(height)});geometry_.Offset({static_cast<float>(anchor-alignment*width),0});
        moving_=initialized && animate;
        if(!moving_)return;
        ++changes_;
        const auto compositor=visual_.Compositor();const auto easing=compositor.CreateLinearEasingFunction();
        auto size=compositor.CreateVector2KeyFrameAnimation(),offset=compositor.CreateVector2KeyFrameAnimation();
        const double duration=width_.settling_seconds();
        sample_frames(duration,now,[&](float progress,Clock::time_point at,bool final){
            const double value=final?width:std::clamp(width_.at(at).position,1.,frame_width);
            size.InsertKeyFrame(progress,{static_cast<float>(value),static_cast<float>(height)},easing);
            const double position=final?anchor:anchor_motion_.at(at).position;
            offset.InsertKeyFrame(progress,{static_cast<float>(position-alignment*value),0},easing);
        });
        const auto timespan=std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(std::chrono::duration<double>(duration));
        size.Duration(timespan);offset.Duration(timespan);geometry_.StartAnimation(L"Size",size);geometry_.StartAnimation(L"Offset",offset);
    }
    void follow_clock(double frame_width,double anchor,double top,double width,double height,
                      const surface_composition::CompositionPropertySet& state){
        if(following_clock_ && std::abs(frame_width-frame_width_)<.1 && std::abs(height-height_)<.1 &&
           std::abs(top-top_)<.1 && std::abs(width-width_.target())<.05 && std::abs(anchor-anchor_)<.05)return;
        place(frame_width,anchor,1,top,width,height,0,false,Clock::now());
        auto size=tray_expression(state,L"Vector2(span - motion.Extent * (1 - motion.Reveal), body)");
        size.SetScalarParameter(L"span",static_cast<float>(width));
        size.SetScalarParameter(L"body",static_cast<float>(height));
        auto offset=tray_expression(state,L"Vector2(leftEdge + motion.Extent * (1 - motion.Reveal), 0)");
        offset.SetScalarParameter(L"leftEdge",static_cast<float>(anchor-width));
        geometry_.StartAnimation(L"Size",size);geometry_.StartAnimation(L"Offset",offset);
        following_clock_=true;
    }
    void reset() noexcept {stop();width_=Spring{};anchor_motion_=Spring{};moving_=following_clock_=false;}
    void close() noexcept {
        stop();try{if(border_){border_.Background(nullptr);surface_xaml::Hosting::ElementCompositionPreview::SetElementChildVisual(border_,nullptr);}if(visual_)visual_.Clip(nullptr);}catch(...){}
        border_=nullptr;visual_=nullptr;geometry_=nullptr;outline_=nullptr;stroke_=nullptr;color_brush_=nullptr;light_=nullptr;layers_=nullptr;tint_=nullptr;blur_paint_=nullptr;blur_brush_=nullptr;
    }
    std::wstring describe()const {
        const auto now=Clock::now();const double width=width_.at(now).position,anchor=anchor_motion_.at(now).position;
        return L" width="+std::to_wstring(width)+L" left="+std::to_wstring(anchor-alignment_*width)+L" anchor="+std::to_wstring(anchor)+L" changes="+std::to_wstring(changes_);
    }
};
}
