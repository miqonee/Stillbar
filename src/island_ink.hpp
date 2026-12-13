#pragma once
#include "island_motion.hpp"
#include <winrt/Windows.UI.ViewManagement.h>
#include <vector>

namespace islands::motion {
inline xm::Media::SolidColorBrush foreground_brush(bool dark){
    using Color=winrt::Windows::UI::Color;
    return xm::Media::SolidColorBrush{dark?Color{255,245,246,250}:Color{255,25,28,34}};
}

// Keep Explorer's own theme and bindings intact. Some tray templates bind
// foreground directly to the Windows palette, bypassing RequestedTheme.
class IslandInk {
    struct Text {
        xm::Controls::TextBlock block{nullptr};
        xa::Storyboard ink{nullptr};
        bool seen=false;
    };
    std::vector<Text> text_;
    xa::Storyboard tray_theme_{nullptr},apps_theme_{nullptr};
    xm::Media::SolidColorBrush brush_{nullptr};
    std::uint64_t next_=0;
    static void stop(xa::Storyboard& animation)noexcept{
        try{if(animation)animation.Stop();}catch(...){}
        animation=nullptr;
    }
    void scan(const xm::DependencyObject& node,unsigned depth){
        using Tree=xm::Media::VisualTreeHelper;
        if(!node || depth>=32)return;
        if(const auto leaf=node.try_as<xm::Controls::TextBlock>()){
            const auto name=leaf.Name();
            if(name==L"InnerTextBlock"){
                const auto parent=Tree::GetParent(leaf).try_as<xm::FrameworkElement>();
                if(!parent || (parent.Name()!=L"Base" && parent.Name()!=L"LanguageInnerTextBlock"))return;
            }else if(name!=L"TimeInnerTextBlock" && name!=L"DateInnerTextBlock" &&
                     name!=L"BatteryTextBlock" && name!=L"LangInnerTextBlock" &&
                     name!=L"LanguageInnerTextBlock")return;
            for(auto& entry:text_)if(entry.block==leaf){entry.seen=true;return;}
            if(text_.size()<64)text_.push_back({leaf,hold(leaf,L"Foreground",brush_),true});
            return;
        }
        const int n=Tree::GetChildrenCount(node);
        for(int i=0;i<n;++i)scan(Tree::GetChild(node,i),depth+1);
    }
public:
    void clear()noexcept{
        for(auto& entry:text_)stop(entry.ink);
        text_.clear();stop(tray_theme_);stop(apps_theme_);
        brush_=nullptr;next_=0;
    }
    void refresh(const xm::FrameworkElement& tray)noexcept{
        if(!brush_ || GetTickCount64()<next_)return;
        next_=GetTickCount64()+500;
        try{
            for(auto& entry:text_)entry.seen=false;
            scan(tray,0);
            std::erase_if(text_,[](Text& entry){if(!entry.seen)stop(entry.ink);return !entry.seen;});
        }catch(...){/* The tray may be rebuilding. Retry on its next layout. */}
    }
    void update(const xm::FrameworkElement& tray,const xm::FrameworkElement& apps,bool dark,bool system)noexcept{
        if(dark==system){clear();return;}
        try{
            if(winrt::Windows::UI::ViewManagement::AccessibilitySettings{}.HighContrast()){clear();return;}
            if(brush_ && (brush_.Color().R>128)==dark)return;
            clear();
            brush_=foreground_brush(dark);
            const auto requested=winrt::box_value(dark?xm::ElementTheme::Dark:xm::ElementTheme::Light);
            try{tray_theme_=hold(tray,L"RequestedTheme",requested);}catch(...){}
            try{apps_theme_=hold(apps,L"RequestedTheme",requested);}catch(...){}
            refresh(tray);
        }catch(...){clear();}
    }
    std::wstring describe()const{
        return L" tray_theme="+std::to_wstring(tray_theme_?1:0)+L" tray_ink="+std::to_wstring(text_.size());
    }
};
}
