#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "config.hpp"
#include "autostart.hpp"
#include "taskbar_startup.hpp"
#include "session.hpp"
#include "resource.h"
#include "shortcut.hpp"
#include "compatibility.hpp"
#include "modern_ui.hpp"
#include "browser_integration.hpp"
#include "updates.hpp"
#include "settings_files.hpp"
#include <commdlg.h>
#include <vector>
#include <commctrl.h>
#include <shellapi.h>
#include <array>
#include <cstdio>
#include <cerrno>
#include <limits>
#include "desktop_services.hpp"
#include "device_query.hpp"
#include "edge.hpp"
#include "panel_layout.hpp"
#include "widget_light.hpp"

namespace {
constexpr wchar_t window_class[]=L"Stillbar.Settings";
constexpr UINT tray_message=WM_APP+32;
constexpr UINT apply_timer=1;
constexpr UINT browser_timer=2;
constexpr UINT update_timer=3;
constexpr UINT release_timer=4;
constexpr UINT copy_timer=5;
constexpr UINT release_interval_ms=60*60*1000;
constexpr UINT reload_message=WM_APP+33;
constexpr UINT show_message=WM_APP+34;
constexpr UINT enable_id=10,disable_id=11,advanced_id=12,autostart_id=13,exit_id=14,mode_id=15,compact_id=16,outline_id=17,popup_outline_id=19,visualizer_id=55,preview_id=57;
LRESULT CALLBACK page_proc(HWND,UINT,WPARAM,LPARAM);
struct Slider {HWND label=nullptr,track=nullptr,value=nullptr;int minimum=0,maximum=0;};
struct App {
    HWND window=nullptr,status=nullptr,enable=nullptr,disable=nullptr,advanced=nullptr,autostart=nullptr,mode=nullptr,compact=nullptr,mode_label=nullptr,outline=nullptr,close_hint=nullptr;
    HFONT font=nullptr,title_font=nullptr;
    HWND title_label=nullptr,subtitle=nullptr,tabs=nullptr,page_hint=nullptr,popup_hint=nullptr,popup_outline=nullptr,divider=nullptr;
    HWND visualizer=nullptr,visualizer_hint=nullptr,preview=nullptr;
    bool popup_page=false;
    HICON icon=nullptr,small_icon=nullptr;
    UINT dpi=96,taskbar_created=0;
    islands::Settings settings=islands::load_settings();
    std::unique_ptr<islands::Session> session;
    std::array<Slider,16> sliders{};
    std::array<HWND,3> island_labels{};
    islands::TaskbarStartup startup;
    bool background=false,dirty=false;
    HRESULT local_error=S_OK;
    islands::WindowsEnvironment environment=islands::windows_environment();
    std::wstring local_detail,last_report;

    int px(int value)const{return MulDiv(value,dpi,96);}
    HWND control(const wchar_t* type,const wchar_t* text,DWORD style,int id,bool page_control=true) {
        const auto handle=CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|style,0,0,0,0,page_control && body?body:window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(handle,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);return handle;
    }
    void move(HWND handle,int x,int y,int width,int height){MoveWindow(handle,px(x),px(y-(body && GetParent(handle)==body?scroll:0)),px(width),px(height),TRUE);}
    void slider(int index,const wchar_t* label,int low,int high,int value) {
        auto& item=sliders[index];item.minimum=low;item.maximum=high;
        item.label=control(L"STATIC",label,SS_LEFT,300+index);
        item.value=control(L"STATIC",L"",SS_RIGHT,400+index);
        item.track=control(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP,100+index);
        SendMessageW(item.track,TBM_SETRANGE,TRUE,MAKELPARAM(low,high));SendMessageW(item.track,TBM_SETPOS,TRUE,value);
    }
    void update_values() {
        for(int index=0;index<16;++index){const int value=static_cast<int>(SendMessageW(sliders[index].track,TBM_GETPOS,0,0));const bool blur=index==10 || index==13;const auto suffix=index==2 || (index>=7 && index<=9) || index==12 || blur?L"%":index==3?L" мс":L" DIP";const auto text=std::to_wstring(blur?MulDiv(value,100,48):value)+suffix;SetWindowTextW(sliders[index].value,text.c_str());}
    }
#include "preferences.inc"
#include "controller.inc"
#include "preview.inc"
#include "settings_ui.inc"
    void update_status() {
        const auto phase=session?session->phase():islands::Phase::disabled;
        const auto error=FAILED(local_error)?local_error:session?session->result():S_OK;
        std::wstring label=L"Отключено — штатная панель Windows";
        if(startup.waiting())label=L"Ожидание панели задач Windows…";
        else if(phase==islands::Phase::waiting || phase==islands::Phase::attached || phase==islands::Phase::probing)label=L"Проверка совместимости и обратимости…";
        else if(phase==islands::Phase::active){
            if(settings.mode==islands::AppearanceMode::windows)label=L"Стандартная панель Windows без плеера";
            else if(active_profile)label=L"Профиль · "+std::wstring(islands::profile_names[active_profile]);
            else if(settings.mode==islands::AppearanceMode::islands)label=L"Включены три островка";
            else label=L"Панель Windows с плеером";
        }
        std::wstring text=label;
        if(FAILED(error))text=environment.describe()+L": "+(FAILED(local_error)?local_detail:session?session->detail():L"Ошибка настройки")+L" ["+islands::error_code(error)+L"]";
        const auto detail=environment.describe()+L" | "+(FAILED(local_error)?local_detail:session?session->detail():std::wstring(label));
        const auto report=detail+L" | "+islands::error_code(error);
        if(report!=last_report){last_report=report;islands::save_compatibility_report(std::filesystem::path(islands::program_path()).parent_path(),detail,error);}
        if(appearance_pending || size_pending)text=L"Настройки не сохранены. Проверьте доступ к папке Stillbar.";
        SetWindowTextW(status,text.c_str());
        const bool starting=phase==islands::Phase::waiting || phase==islands::Phase::attached || phase==islands::Phase::probing;
        const bool can_disable=startup.waiting() || phase==islands::Phase::active;
        EnableWindow(enable,!starting && !can_disable);EnableWindow(disable,can_disable);
        EnableWindow(preview,phase==islands::Phase::active && settings.mode!=islands::AppearanceMode::windows);
        ShowWindow(enable,can_disable?SW_HIDE:SW_SHOW);ShowWindow(disable,can_disable?SW_SHOW:SW_HIDE);
    }
    HRESULT enable_now() {
        const auto phase=session?session->phase():islands::Phase::disabled;
        if(startup.wanted() && phase!=islands::Phase::disabled && phase!=islands::Phase::failed)return S_OK;
        startup.cancel();
        environment=islands::windows_environment();local_error=S_OK;local_detail.clear();
        if(!environment.supported()){local_error=FAILED(environment.result)?environment.result:HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);local_detail=L"Требуется Windows 11 x64; не удалось подтвердить платформу.";update_status();return local_error;}
        const auto module=(std::filesystem::path(islands::program_path()).parent_path()/L"Stillbar.Core.dll").wstring();
        local_error=islands::verify_core_version(module);
        if(FAILED(local_error)){local_detail=local_error==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)?L"Версии EXE и Core.dll не совпадают. Распакуйте комплект целиком.":L"Проверка Core.dll: файл отсутствует или не содержит версию комплекта.";update_status();return local_error;}
        if(session && session->phase()==islands::Phase::failed)session.reset();
        if(!session)session=std::make_unique<islands::Session>();
        const auto active=effective();
        local_error=session->start(window,active,module);
        startup.started(local_error,GetTickCount64());
        if(startup.waiting()){session.reset();local_error=S_OK;}
        else local_detail=L"Создание канала управления Explorer.";
        update_status();return local_error;
    }
    void taskbar_ready(ULONGLONG now,bool broadcast){
        if(broadcast)tray(NIM_ADD);
        if(!startup.wanted())return;
        const auto pid=islands::taskbar_process();
        switch(startup.observe(now,pid,session?session->explorer_pid():0)){
        case islands::TaskbarStartup::Action::connect:
            if(!broadcast)tray(NIM_ADD);
            session.reset();
            refresh_monitors();load_options();layout();
            enable_now();
            break;
        case islands::TaskbarStartup::Action::timeout:
            local_error=HRESULT_FROM_WIN32(WAIT_TIMEOUT);
            local_detail=L"Панель задач Windows пока недоступна. Жду уведомления от Проводника.";
            update_status();break;
        case islands::TaskbarStartup::Action::none:break;
        }
    }
    void disable_now(){
        startup.cancel();
        if(session)session->disable();
        update_status();
    }
    void save_pending(){
        if(!dirty && !appearance_pending)return;
        appearance_pending=!islands::save_settings(settings);
        dirty=false;
    }
    void settings_changed() {
        settings.radius=static_cast<double>(SendMessageW(sliders[0].track,TBM_GETPOS,0,0));settings.inset=static_cast<double>(SendMessageW(sliders[1].track,TBM_GETPOS,0,0));settings.opacity=static_cast<double>(SendMessageW(sliders[2].track,TBM_GETPOS,0,0))/100.;settings.animation_ms=static_cast<std::uint32_t>(SendMessageW(sliders[3].track,TBM_GETPOS,0,0));
        settings.popup_blur=static_cast<std::uint32_t>(SendMessageW(sliders[10].track,TBM_GETPOS,0,0));
        settings.popup_radius=static_cast<double>(SendMessageW(sliders[11].track,TBM_GETPOS,0,0));settings.popup_opacity=static_cast<double>(SendMessageW(sliders[12].track,TBM_GETPOS,0,0))/100.;
        for(int index=0;index<3;++index){settings.radii[index]=static_cast<double>(SendMessageW(sliders[4+index].track,TBM_GETPOS,0,0));settings.opacities[index]=static_cast<double>(SendMessageW(sliders[7+index].track,TBM_GETPOS,0,0))/100.;}
        settings.island_blur=static_cast<std::uint32_t>(SendMessageW(sliders[13].track,TBM_GETPOS,0,0));settings.popup_gap=static_cast<double>(SendMessageW(sliders[14].track,TBM_GETPOS,0,0));settings.apps_width=static_cast<double>(SendMessageW(sliders[15].track,TBM_GETPOS,0,0));
        settings=islands::normalize(settings);update_values();
        dirty=true;InvalidateRect(demo,nullptr,FALSE);
        SetTimer(window,apply_timer,60,nullptr);
    }
    void reload_settings(){
        dirty=false;appearance_pending=false;settings=islands::load_settings();const int values[]{static_cast<int>(settings.radius),static_cast<int>(settings.inset),islands::opacity_percent(settings.opacity),static_cast<int>(settings.animation_ms),static_cast<int>(settings.radii[0]),static_cast<int>(settings.radii[1]),static_cast<int>(settings.radii[2]),islands::opacity_percent(settings.opacities[0]),islands::opacity_percent(settings.opacities[1]),islands::opacity_percent(settings.opacities[2]),static_cast<int>(settings.popup_blur),static_cast<int>(settings.popup_radius),islands::opacity_percent(settings.popup_opacity),static_cast<int>(settings.island_blur),static_cast<int>(settings.popup_gap),static_cast<int>(settings.apps_width)};
        for(int index=0;index<16;++index)SendMessageW(sliders[index].track,TBM_SETPOS,TRUE,values[index]);
        SendMessageW(compact,BM_SETCHECK,settings.compact_background?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(outline,BM_SETCHECK,settings.player_outline?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(advanced,BM_SETCHECK,settings.advanced?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(popup_outline,BM_SETCHECK,settings.popup_outline?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(visualizer,BM_SETCHECK,settings.popup_visualizer?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(apps_auto,BM_SETCHECK,settings.apps_autosize?BST_CHECKED:BST_UNCHECKED,0);
        load_options();apply_shortcuts();update_values();layout();apply_now();update_status();
    }
    void tray(DWORD action,bool notify=false) {
        NOTIFYICONDATAW data{sizeof(data)};
        data.hWnd=window;data.uID=1;data.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
        data.uCallbackMessage=tray_message;data.hIcon=small_icon;
        const auto tip=available?L"Stillbar — доступна версия "+available->tag.substr(1):std::wstring(L"Stillbar");
        wcscpy_s(data.szTip,tip.c_str());
        if(notify){
            data.uFlags|=NIF_INFO;data.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
            wcscpy_s(data.szInfoTitle,tip.c_str());
            wcscpy_s(data.szInfo,L"Откройте Stillbar, чтобы установить обновление и перезапустить программу.");
        }
        Shell_NotifyIconW(action,&data);
    }
    void show_updates(){
        page=3;scroll=0;layout();
        ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);
        SetFocus(update_action);
    }
    void tray_menu(){
        POINT point{};GetCursorPos(&point);
        const auto menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,1,L"Настройки");
        if(available){
            const auto label=L"Обновить до "+available->tag.substr(1);
            AppendMenuW(menu,updates.busy()?MF_GRAYED:MF_STRING,4,label.c_str());
        }
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        for(unsigned i=0;i<ARRAYSIZE(islands::profile_names);++i)
            AppendMenuW(menu,MF_STRING|(settings.behavior.profile==i?MF_CHECKED:0),20+i,islands::profile_names[i]);
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,2,L"Отключить");
        AppendMenuW(menu,MF_STRING,3,L"Выход и восстановление панели");
        SetForegroundWindow(window);
        const auto selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,window,nullptr);
        DestroyMenu(menu);
        if(selected>=20 && selected<20+static_cast<int>(ARRAYSIZE(islands::profile_names)))choose_profile(selected-20);
        switch(selected){
        case 1: ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);break;
        case 2: disable_now();break;
        case 3: exit();break;
        case 4: install_update();break;
        }
    }
    void exit() {
        startup.cancel();KillTimer(window,apply_timer);save_pending();restore_edge();
        if(session){const auto result=session->stop();if(FAILED(result)){local_error=result;update_status();ShowWindow(window,SW_RESTORE);return;}session.reset();}
        DestroyWindow(window);
    }
};

LRESULT CALLBACK page_proc(HWND window,UINT message,WPARAM wparam,LPARAM lparam){
    auto app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
    if(!app)return DefWindowProcW(window,message,wparam,lparam);
    switch(message){
    case WM_PAINT:app->paint(window,true);return 0;
    case WM_ERASEBKGND:return 1;
    case islands::modern::focus_changed:app->reveal_control(reinterpret_cast<HWND>(lparam));return 0;
    case WM_LBUTTONDOWN:SetFocus(window);return 0;
    case WM_VSCROLL:app->scroll_page(LOWORD(wparam));return 0;
    case WM_MOUSEWHEEL:app->scroll_page(0,GET_WHEEL_DELTA_WPARAM(wparam));return 0;
    case WM_COMMAND:case WM_NOTIFY:case WM_HSCROLL:case WM_DRAWITEM:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLORLISTBOX:return SendMessageW(app->window,message,wparam,lparam);
    }
    return DefWindowProcW(window,message,wparam,lparam);
}

LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    auto app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);app->window=window;SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
    if(!app)return DefWindowProcW(window,message,wparam,lparam);
    if(message==app->shell_message && message && wparam==HSHELL_FLASH){app->events.live.attention_until=GetTickCount64()+3500;return 0;}
    if(message==app->taskbar_created && app->taskbar_created){
        const auto now=GetTickCount64();app->taskbar_ready(now,true);app->display_deadline=now+1000;return 0;
    }
    switch(message){
    case WM_CREATE:app->create_controls();app->tray(NIM_ADD);app->start_desktop();return 0;
    case WM_ACTIVATE:
        if(LOWORD(wparam)!=WA_INACTIVE && app->page==3 && app->autostart)app->refresh_autostart();
        break;
    case WM_DISPLAYCHANGE:app->display_deadline=GetTickCount64()+1000;return 0;
    case WM_DEVICECHANGE:app->device_monitor.invalidate();return TRUE;
    case WM_POWERBROADCAST:
        if(wparam==PBT_APMRESUMEAUTOMATIC)app->device_monitor.invalidate(true);
        if(wparam==PBT_POWERSETTINGCHANGE && lparam){
            const auto& value=*reinterpret_cast<const POWERBROADCAST_SETTING*>(lparam);
            if(value.PowerSetting==App::brightness_guid && value.DataLength>=sizeof(DWORD)){
                DWORD n=0;memcpy(&n,value.Data,sizeof(n));
                if(n<=100 && app->events.brightness>=0 && n!=static_cast<DWORD>(app->events.brightness))app->events.notify(L"Яркость",n);
                app->events.brightness=static_cast<int>(n);
            }
        }
        return TRUE;
    case WM_HOTKEY:
        if(wparam==1 && app->session)app->session->send(islands::Command::expand_media);
        if(wparam==2)app->choose_profile((app->settings.behavior.profile+1)%6);
        return 0;
    case WM_ENDSESSION:if(wparam){app->save_pending();app->restore_edge();}return 0;
    case islands::status_message:
        if(app->session){
            const auto phase=app->session->phase();
            if(phase==islands::Phase::failed && app->startup.wanted() &&
               app->session->result()==HRESULT_FROM_WIN32(ERROR_PROCESS_ABORTED)){
                app->session.reset();
                app->startup.wait(GetTickCount64());
            }
            if(phase==islands::Phase::active){
                const auto shared=app->session->shared();
                if(shared && shared->open_source)app->desktop_tick();
                else app->sync_edge();
            }
            if(phase==islands::Phase::disabled || phase==islands::Phase::failed){app->restore_edge();app->sleep_index=0;SendMessageW(GetDlgItem(app->body,App::sleep_action),CB_SETCURSEL,0,0);}
        }
        app->update_status();return 0;
    case reload_message:app->reload_settings();return 0;
    case show_message:ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return 0;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLORLISTBOX:{const auto dc=reinterpret_cast<HDC>(wparam);const auto item=reinterpret_cast<HWND>(lparam);const bool content=GetParent(item)==app->body || message==WM_CTLCOLORLISTBOX;SetBkMode(dc,TRANSPARENT);SetBkColor(dc,content?app->palette.card:app->palette.background);SetTextColor(dc,!IsWindowEnabled(item) || item==app->subtitle || item==app->close_hint || item==app->visualizer_hint || item==app->popup_hint || item==app->page_hint?app->palette.muted:app->palette.text);return reinterpret_cast<LRESULT>(content?app->card_brush:app->background_brush);}
    case WM_PAINT:app->paint(window,false);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_EXITSIZEMOVE:app->save_window_size();app->update_status();return 0;
    case WM_GETMINMAXINFO:{const auto limits=reinterpret_cast<MINMAXINFO*>(lparam);RECT minimum{0,0,app->px(720),app->px(520)};AdjustWindowRectExForDpi(&minimum,WS_OVERLAPPEDWINDOW,FALSE,0,app->dpi);limits->ptMinTrackSize={minimum.right-minimum.left,minimum.bottom-minimum.top};return 0;}
    case WM_SIZE:if(app->body && wparam!=SIZE_MINIMIZED)app->layout(false);return 0;
    case WM_SHOWWINDOW:
        if(!wparam)KillTimer(window,browser_timer);
        else if(app->body){
            app->check_if_due();
            if(app->page==4){SetTimer(window,browser_timer,2000,nullptr);app->browser_status();}
        }
        return 0;
    case WM_MOUSEWHEEL:app->scroll_page(0,GET_WHEEL_DELTA_WPARAM(wparam));return 0;
    case WM_DRAWITEM:if(wparam==App::demo_id){app->draw_preview(*reinterpret_cast<DRAWITEMSTRUCT*>(lparam));return TRUE;}islands::modern::button(*reinterpret_cast<DRAWITEMSTRUCT*>(lparam),app->palette,app->font,app->symbols,app->page,app->dpi);return TRUE;
    case WM_HSCROLL:app->options_scroll(reinterpret_cast<HWND>(lparam));app->settings_changed();return 0;
    case WM_TIMER:
        if(wparam==App::preview_timer){
            if(IsWindowVisible(app->demo))InvalidateRect(app->demo,nullptr,FALSE);
            else{app->demo_start=app->effects_start=0;KillTimer(window,App::preview_timer);}
        }else if(wparam==App::desktop_timer)app->desktop_tick();
        else if(wparam==apply_timer){KillTimer(window,apply_timer);app->save_pending();app->apply_now();app->update_status();}
        else if(wparam==browser_timer)app->browser_status();
        else if(wparam==update_timer)app->finish_update();
        else if(wparam==release_timer)app->check_for_updates();
        else if(wparam==copy_timer)app->clear_copy_feedback();
        return 0;
    case WM_COMMAND:
        if(LOWORD(wparam)==App::demo_id){app->animate_preview();return 0;}
        if(LOWORD(wparam)>=490){if(app->options_command(LOWORD(wparam),HIWORD(wparam)))app->settings_changed();return 0;}
        if(LOWORD(wparam)>=60 && LOWORD(wparam)<=67){
            app->page=LOWORD(wparam)-60;app->scroll=0;app->layout(false);
            if(app->page==3)app->check_if_due();
            return 0;
        }
        switch(LOWORD(wparam)){
        case enable_id:app->enable_now();return 0;
        case disable_id:app->disable_now();return 0;
        case advanced_id:app->settings.advanced=SendMessageW(app->advanced,BM_GETCHECK,0,0)==BST_CHECKED;app->layout();app->settings_changed();return 0;
        case mode_id:if(HIWORD(wparam)==CBN_SELCHANGE){
            const auto chosen=SendMessageW(app->mode,CB_GETCURSEL,0,0);
            if(chosen<0 || chosen>2)return 0;
            islands::select_mode(app->settings,static_cast<islands::AppearanceMode>(chosen));
            app->load_options();app->layout();app->settings_changed();
        }return 0;
        case App::clock_id:if(HIWORD(wparam)==BN_CLICKED){
            islands::select_clock(app->settings,SendMessageW(app->minimal_time,BM_GETCHECK,0,0)==BST_CHECKED);
            app->load_options();app->layout();app->settings_changed();
        }return 0;
        case App::battery_background_id:if(HIWORD(wparam)==BN_CLICKED){
            app->settings.battery_background=SendMessageW(app->battery_background,BM_GETCHECK,0,0)==BST_CHECKED;
            app->settings_changed();
        }return 0;
        case App::battery_id:if(HIWORD(wparam)==CBN_SELCHANGE){
            const auto selected=SendMessageW(app->battery_mode,CB_GETCURSEL,0,0);
            if(selected<0 || selected>islands::all_devices)return 0;
            app->settings.behavior.devices=static_cast<unsigned>(selected);
            app->layout();app->settings_changed();
        }return 0;
        case compact_id:app->settings.compact_background=SendMessageW(app->compact,BM_GETCHECK,0,0)==BST_CHECKED;app->settings_changed();return 0;
        case outline_id:app->settings.player_outline=SendMessageW(app->outline,BM_GETCHECK,0,0)==BST_CHECKED;app->settings_changed();return 0;
        case popup_outline_id:app->settings.popup_outline=SendMessageW(app->popup_outline,BM_GETCHECK,0,0)==BST_CHECKED;app->settings_changed();return 0;
        case visualizer_id:app->settings.popup_visualizer=SendMessageW(app->visualizer,BM_GETCHECK,0,0)==BST_CHECKED;app->layout();app->settings_changed();return 0;
        case App::dock_id:if(HIWORD(wparam)==BN_CLICKED){
            app->settings.behavior.dock=SendMessageW(app->dock_toggle,BM_GETCHECK,0,0)==BST_CHECKED;
            app->settings_changed();
        }return 0;
        case 58:app->settings.apps_autosize=SendMessageW(app->apps_auto,BM_GETCHECK,0,0)==BST_CHECKED;app->layout(false);app->settings_changed();return 0;
        case 73:app->page=0;app->scroll=0;app->layout(false);SetFocus(app->mode);return 0;
        case 72:{const auto folder=std::filesystem::path(islands::program_path()).parent_path().wstring();ShellExecuteW(window,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);return 0;}
        case 75:app->prepare_browser();return 0;
        case App::browser_id:if(HIWORD(wparam)==CBN_SELCHANGE)app->select_browser();return 0;
        case 76:app->browser_error.clear();app->browser_status();return 0;
        case islands::modern::address_copy_id:app->copy_path(app->browser_address);return 0;
        case islands::modern::extension_copy_id:app->copy_path(app->browser_location);return 0;
        case islands::modern::settings_copy_id:app->copy_path(app->settings_location);return 0;
        case 92:app->import_settings();return 0;
        case 81:app->show_browser_folder();return 0;
        case 85:if(app->available)app->install_update();else app->check_for_updates();return 0;
        case 88:app->install_update();return 0;
        case 86:ShellExecuteW(window,L"open",L"https://github.com/miqonee/Stillbar/releases",nullptr,nullptr,SW_SHOWNORMAL);return 0;
        case 77:app->disable_browser();return 0;
        case preview_id:if(app->session)app->session->send(islands::Command::preview_media);return 0;
        case autostart_id:{
            const bool checked=SendMessageW(app->autostart,BM_GETCHECK,0,0)==BST_CHECKED;
            const auto result=islands::autostart::set(checked,islands::program_path());
            app->refresh_autostart();
            if(result!=ERROR_SUCCESS){
                const auto text=result==ERROR_FILENAME_EXCED_RANGE
                    ?std::wstring(L"Путь для автозапуска слишком длинный. Перенесите Stillbar в папку с более коротким путём.")
                    :L"Не удалось изменить автозапуск Stillbar. Код ошибки Windows "+std::to_wstring(result)+L".";
                MessageBoxW(window,text.c_str(),L"Автозапуск Stillbar",MB_OK|MB_ICONWARNING);
            }
            return 0;
        }
        case exit_id:app->exit();return 0;
        }
        break;
    case tray_message:
        if(lparam==WM_LBUTTONDBLCLK){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);}
        if(lparam==WM_RBUTTONUP)app->tray_menu();
        if(lparam==NIN_BALLOONUSERCLICK)app->show_updates();
        return 0;
    case WM_SETTINGCHANGE:app->theme();if(wparam==SPI_SETDESKWALLPAPER){app->wallpaper_rgb=0;app->request_color();}if(!app->applying)SetTimer(window,apply_timer,90,nullptr);return 0;
    case WM_DPICHANGED:{app->dpi=HIWORD(wparam);app->update_fonts();const auto bounds=reinterpret_cast<RECT*>(lparam);SetWindowPos(window,nullptr,bounds->left,bounds->top,bounds->right-bounds->left,bounds->bottom-bounds->top,SWP_NOZORDER|SWP_NOACTIVATE);app->layout(false);return 0;}
    case WM_CLOSE:ShowWindow(window,SW_HIDE);return 0;
    case WM_DESTROY:app->save_pending();app->end_desktop();if(app->background_brush)DeleteObject(app->background_brush);if(app->card_brush)DeleteObject(app->card_brush);if(app->symbols)DeleteObject(app->symbols);KillTimer(window,apply_timer);app->tray(NIM_DELETE);app->session.reset();if(app->font)DeleteObject(app->font);if(app->title_font)DeleteObject(app->title_font);if(app->icon)DestroyIcon(app->icon);if(app->small_icon)DestroyIcon(app->small_icon);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(window,message,wparam,lparam);
}

void console_line(std::wstring text) {
    auto output=GetStdHandle(STD_OUTPUT_HANDLE);if(!output || output==INVALID_HANDLE_VALUE){AttachConsole(ATTACH_PARENT_PROCESS);output=GetStdHandle(STD_OUTPUT_HANDLE);}
    text+=L"\r\n";DWORD mode=0,written=0;
    if(GetConsoleMode(output,&mode)){WriteConsoleW(output,text.c_str(),static_cast<DWORD>(text.size()),&written,nullptr);return;}
    const int bytes=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);std::string utf8(bytes,'\0');WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),utf8.data(),bytes,nullptr,nullptr);WriteFile(output,utf8.data(),bytes,&written,nullptr);
}
int command_line(const std::wstring& command) {
    if(command==L"--prepare-browser" || command==L"--refresh-browser"){
        const auto dir=std::filesystem::path(islands::program_path()).parent_path();
        return static_cast<int>(islands::browser::configure(dir,command==L"--refresh-browser"));
    }
    if(command==L"--uninstall"){
        const auto program=islands::program_path();
        const auto removed=islands::browser::remove_owned(std::filesystem::path(program).parent_path());
        if(removed!=ERROR_SUCCESS)return static_cast<int>(removed);
        return static_cast<int>(islands::autostart::set(false,program));
    }
    islands::SharedState state;
    if(command==L"--sources"){
        if(FAILED(islands::existing_command(islands::Command::none,nullptr,&state)))return 2;
        console_line(state.media_sources);return 0;
    }
    if(command.starts_with(L"--source=")){
        const auto value=command.substr(9);wchar_t* end=nullptr;errno=0;
        const auto id=value==L"auto"?0:wcstoull(value.c_str(),&end,10);
        if(value!=L"auto" && (value.empty() || value[0]<L'0' || value[0]>L'9' || !end || *end || errno==ERANGE))return 1;
        islands::MediaRequest request;request.source=id;
        return FAILED(islands::existing_command(islands::Command::select_media_source,nullptr,nullptr,&request))?2:0;
    }
    if(command.starts_with(L"--seek=")){
        const auto value=command.substr(7);wchar_t* end=nullptr;const double seconds=wcstod(value.c_str(),&end);
        if(value.empty() || !end || *end || !std::isfinite(seconds) || seconds<0 || seconds>static_cast<double>(std::numeric_limits<std::int64_t>::max()/10'000'000))return 1;
        if(FAILED(islands::existing_command(islands::Command::none,nullptr,&state)))return 2;
        islands::MediaRequest request;request.position=static_cast<std::int64_t>(std::llround(seconds*10'000'000));request.revision=state.media_revision;request.source=state.active_source;
        return FAILED(islands::existing_command(islands::Command::seek_media,nullptr,nullptr,&request))?2:0;
    }
    if(command==L"--media")return FAILED(islands::existing_command(islands::Command::expand_media))?2:0;
    if(command==L"--preview")return FAILED(islands::existing_command(islands::Command::preview_media))?2:0;
    if(command==L"--install-shortcut"){
        const auto result=islands::install_start_shortcut();console_line(SUCCEEDED(result)?L"Start menu shortcut installed":L"Unable to create Start menu shortcut");return FAILED(result)?2:0;
    }
    if(command==L"--status"){
        const auto result=islands::existing_command(islands::Command::none,nullptr,&state);
        if(FAILED(result)){console_line(L"disabled | "+islands::windows_environment().describe()+(result==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)?L" | IPC: версия запущенного контроллера не совпадает":L""));return result==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH)?2:0;}
        const auto window=FindWindowW(window_class,nullptr);console_line(std::wstring(islands::phase_name(static_cast<islands::Phase>(state.phase)))+L" | window="+(window && IsWindowVisible(window)?L"shown":L"hidden")+L" | source="+std::to_wstring(state.active_source)+L" | "+state.detail);return state.phase==static_cast<LONG>(islands::Phase::failed)?1:0;
    }
    if(command==L"--hide" || command==L"--exit" || command==L"--show"){
        if(const auto window=FindWindowW(window_class,nullptr))PostMessageW(window,command==L"--show"?show_message:command==L"--hide"?WM_CLOSE:WM_COMMAND,command==L"--exit"?exit_id:0,0);
        return 0;
    }
    if(command==L"--inspect" || command==L"--apply"){
        if(command==L"--apply"){if(const auto window=FindWindowW(window_class,nullptr)){PostMessageW(window,reload_message,0,0);return 0;}}
        const auto settings=islands::load_settings();
        return FAILED(islands::existing_command(command==L"--inspect"?islands::Command::inspect:islands::Command::apply,command==L"--apply"?&settings:nullptr))?2:0;
    }
    if(command!=L"--enable" && command!=L"--disable"){console_line(L"Stillbar.exe [--enable | --disable | --status]");return 1;}
    if(const auto window=FindWindowW(window_class,nullptr)){
        const bool enable=command==L"--enable";
        if(!PostMessageW(window,WM_COMMAND,enable?enable_id:disable_id,0))return 2;
        console_line(enable?L"enable requested":L"disable requested");return 0;
    }
    const auto result=islands::existing_command(command==L"--enable"?islands::Command::enable:islands::Command::disable);
    if(SUCCEEDED(result)){console_line(command==L"--enable"?L"enable requested":L"disable requested");return 0;}
    if(command==L"--disable"){console_line(L"disabled");return 0;}
    auto launch=L"\""+islands::program_path()+L"\" --background";STARTUPINFOW start{sizeof(start)};PROCESS_INFORMATION process{};
    if(!CreateProcessW(nullptr,launch.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&process))return 2;
    CloseHandle(process.hThread);CloseHandle(process.hProcess);console_line(L"starting");return 0;
}
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    SetCurrentProcessExplicitAppUserModelID(islands::app_id);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES|ICC_TAB_CLASSES|ICC_HOTKEY_CLASS};InitCommonControlsEx(&controls);
    int count=0;const auto arguments=CommandLineToArgvW(GetCommandLineW(),&count);const std::wstring argument=count>1?arguments[1]:L"";LocalFree(arguments);
    if(argument.starts_with(L"--guard="))return islands::EdgeMode::watch(wcstoul(argument.c_str()+8,nullptr,10));
    const bool setup=argument==L"--browsers";
    const bool updated=argument==L"--updated-active" || argument==L"--updated-inactive";
    if(const auto legacy=FindWindowW(L"TaskbarIslands.Settings",nullptr);legacy && (argument.empty() || argument==L"--background" || argument==L"--enable" || setup || updated)){
        if(argument!=L"--background")MessageBoxW(nullptr,L"Сначала завершите предыдущую TaskbarIslands через «Завершить работу», затем запустите Stillbar.",L"Stillbar — переход на новую версию",MB_OK|MB_ICONINFORMATION);
        return 2;
    }
    if(!argument.empty() && argument!=L"--background" && !setup && !updated)return command_line(argument);
    if(const auto existing=FindWindowW(window_class,nullptr)){
        DWORD running_id=0;GetWindowThreadProcessId(existing,&running_id);const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,running_id);
        wchar_t running_path[32768]{};DWORD length=ARRAYSIZE(running_path);bool mismatch=false;
        if(process){if(QueryFullProcessImageNameW(process,0,running_path,&length))mismatch=islands::verify_core_version(running_path)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);CloseHandle(process);}
        if(mismatch){
            if(argument!=L"--background"){const auto message=L"Уже запущена другая версия Stillbar:\n"+std::wstring(running_path)+L"\n\nЗавершите её через «Завершить работу», затем запустите новый комплект ещё раз.";MessageBoxW(nullptr,message.c_str(),L"Stillbar — другая версия",MB_OK|MB_ICONINFORMATION);ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);}return 2;
        }
        if(argument==L"--background")PostMessageW(existing,WM_COMMAND,enable_id,0);else{if(setup)PostMessageW(existing,WM_COMMAND,64,0);ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);}return 0;
    }
    struct Apartment {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~Apartment(){if(SUCCEEDED(hr))CoUninitialize();}} apartment;
    App app;app.background=argument==L"--background";app.taskbar_created=RegisterWindowMessageW(L"TaskbarCreated");
    if(setup)app.page=4;
    if(updated){app.page=3;app.checked_at=GetTickCount64();}
    WNDCLASSW type{};type.lpfnWndProc=window_proc;type.hInstance=instance;type.lpszClassName=window_class;type.hCursor=LoadCursorW(nullptr,IDC_ARROW);type.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(IDI_STILLBAR));type.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);RegisterClassW(&type);
    const auto window=CreateWindowExW(0,window_class,L"Stillbar — настройки",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,680,620,nullptr,nullptr,instance,&app);
    if(!window)return 3;
    if(app.background){ShowWindow(window,SW_HIDE);app.enable_now();}else ShowWindow(window,show);
    if(argument==L"--updated-active")app.enable_now();
    if(updated){
        const auto text=L"Установлена версия "+app.version_text()+L". Настройки сохранены.";
        SetWindowTextW(app.update_hint,text.c_str());
        SetTimer(window,release_timer,release_interval_ms,nullptr);
    }else app.check_if_due();
    islands::updates::cleanup();
    MSG message{};while(GetMessageW(&message,nullptr,0,0)>0){
        if(message.message==WM_LBUTTONDOWN || message.message==WM_RBUTTONDOWN)SendMessageW(window,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS),0);
        else if(message.message==WM_KEYDOWN)SendMessageW(window,WM_CHANGEUISTATE,MAKEWPARAM(UIS_CLEAR,UISF_HIDEFOCUS),0);
        if(message.message==WM_KEYDOWN){
            const int id=GetDlgCtrlID(message.hwnd);
            if(islands::modern::copy_field(id) && (message.wParam==VK_RETURN ||
               (message.wParam==L'C' && (GetKeyState(VK_CONTROL)&0x8000)))){
                SendMessageW(message.hwnd,BM_CLICK,0,0);continue;
            }
            if(id>=60 && id<=67 && (message.wParam==VK_UP || message.wParam==VK_DOWN)){app.page=(id-60+(message.wParam==VK_UP?7:1))%8;app.scroll=0;app.layout(false);SetFocus(app.navigation[app.page]);continue;}
            if(message.hwnd==app.body && (message.wParam==VK_PRIOR || message.wParam==VK_NEXT || message.wParam==VK_HOME || message.wParam==VK_END)){app.scroll_page(message.wParam==VK_PRIOR?SB_PAGEUP:message.wParam==VK_NEXT?SB_PAGEDOWN:message.wParam==VK_HOME?SB_TOP:SB_BOTTOM);continue;}
        }
        if(!IsDialogMessageW(window,&message)){TranslateMessage(&message);DispatchMessageW(&message);}
    }
    return 0;
}
