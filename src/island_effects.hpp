#pragma once
#include "panel_layout.hpp"
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

namespace islands::motion {
namespace fx=winrt::Windows::UI::Composition;
class IslandEffects {
    using Color=winrt::Windows::UI::Color;
    using Preview=winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;
    fx::ShapeVisual shade_{nullptr};
    fx::ContainerVisual gleam_{nullptr};
    bool lit_=false,dark_=false;
    float x_=0,depth_=-1,intensity_=0;
    double width_=0,height_=0;
    HRESULT error_=S_OK;

    void create_glint(const fx::ContainerVisual& layers,const fx::ShapeVisual& outline,bool dark){
        if(gleam_)layers.Children().Remove(gleam_);
        const auto c=layers.Compositor();
        gleam_=c.CreateContainerVisual();gleam_.Opacity(0);lit_=false;dark_=dark;
        const auto add=[&](float width,float height,Color color){
            const auto lamp=c.CreateSpriteVisual();
            const auto brush=c.CreateRadialGradientBrush();
            brush.EllipseCenter({.5f,0});brush.EllipseRadius({.5f,1});
            brush.ColorStops().Append(c.CreateColorGradientStop(0,color));
            color.A=static_cast<std::uint8_t>(color.A*.48f);
            brush.ColorStops().Append(c.CreateColorGradientStop(.46f,color));
            color.A=0;brush.ColorStops().Append(c.CreateColorGradientStop(1,color));
            lamp.Size({width,height});lamp.Offset({-width/2,0,0});lamp.Brush(brush);
            gleam_.Children().InsertAtTop(lamp);
        };
        add(136,43,dark?Color{88,202,225,255}:Color{78,68,129,219});
        add(88,4,dark?Color{235,245,251,255}:Color{202,55,128,223});
        layers.Children().InsertBelow(gleam_,outline);
    }
public:
    // A single soft edge made of nested strokes. Reuse the animated clip
    // geometry so the shadow follows both the clock and the changing app row.
    void shade(const winrt::Windows::UI::Xaml::Controls::Border& host,
               const fx::CompositionRoundedRectangleGeometry& geometry,Number strength)noexcept{
        if(!strength || FAILED(error_))return;
        try{
            if(!shade_){
                const auto c=geometry.Compositor();
                shade_=c.CreateShapeVisual();
                for(int i=4;i>=1;--i){
                    const auto edge=c.CreateSpriteShape(geometry);
                    edge.StrokeThickness(2.f*i);
                    edge.StrokeBrush(c.CreateColorBrush({static_cast<std::uint8_t>(88-18*i),0,0,0}));
                    shade_.Shapes().Append(edge);
                }
                Preview::SetElementChildVisual(host,shade_);
            }
            if(width_!=host.Width() || height_!=host.Height()){
                width_=host.Width();height_=host.Height();
                shade_.Size({static_cast<float>(width_),static_cast<float>(height_)});
            }
            const auto depth=static_cast<float>(shadow_strength(strength));
            if(depth_==depth)return;
            shade_.Opacity(depth);shade_.Offset({5,5+1.35f*depth,0});depth_=depth;
        }catch(...){error_=winrt::to_hresult();}
    }
    void highlight(const fx::ContainerVisual& layers,const fx::ShapeVisual& outline,
                   bool show,double local_x,bool dark,Number duration,Number level)noexcept{
        if(FAILED(error_) || (!show && !lit_))return;
        try{
            if(show && (!gleam_ || dark_!=dark))create_glint(layers,outline,dark);
            const auto c=gleam_.Compositor();
            const auto x=static_cast<float>(local_x);
            if(show && (!lit_ || std::abs(x-x_)>.1f)){
                x_=x;
                if(!lit_ || !duration){gleam_.StopAnimation(L"Offset");gleam_.Offset({x,0,0});}
                else{
                    const auto slide=c.CreateVector3KeyFrameAnimation();
                    slide.InsertExpressionKeyFrame(0,L"this.StartingValue");
                    slide.InsertKeyFrame(1,{x,0,0},c.CreateLinearEasingFunction());
                    slide.Duration(std::chrono::milliseconds(42));
                    gleam_.StartAnimation(L"Offset",slide);
                }
            }
            const float target=show?glint_strength(level):0.f;
            if(lit_==show && target==intensity_)return;
            lit_=show;
            intensity_=target;
            if(!duration){gleam_.StopAnimation(L"Opacity");gleam_.Opacity(target);return;}
            const auto fade=c.CreateScalarKeyFrameAnimation();
            fade.InsertExpressionKeyFrame(0,L"this.StartingValue");
            fade.InsertKeyFrame(1,target);fade.Duration(std::chrono::milliseconds(duration));
            gleam_.StartAnimation(L"Opacity",fade);
        }catch(...){error_=winrt::to_hresult();}
    }
    bool lit()const{return lit_;}
    HRESULT error()const{return error_;}
};
}
