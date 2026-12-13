    islands::EdgeMode edge_mode;
    islands::EdgeIndicators indicators;
    islands::SystemEvents events;
    islands::peripherals::Monitor device_monitor;
    islands::Lyrics lyrics;
    HPOWERNOTIFY brightness_event=nullptr;
    UINT shell_message=0;
    int sleep_index=0;
    ULONGLONG last_policy=0,display_deadline=0;
    std::future<COLORREF> wallpaper_request;
    islands::Number wallpaper_rgb=0,active_profile=0,battery=0,night=0;
    HWND last_window=nullptr;
    std::wstring active_process;
    bool edge_active=false,applying=false;
    static constexpr UINT desktop_timer=6;
    static constexpr GUID brightness_guid{0x8ffee2c6,0x2d01,0x46be,{0xad,0xb9,0x39,0x8a,0xdd,0xc5,0xb4,0xff}};
    bool confirm_edge(){
        if(edge_active || edge_ok || islands::EdgeMode::enabled())return true;
        edge_ok=MessageBoxW(window,L"Stillbar включит автоскрытие Windows на всех экранах. При отключении режима или выходе из программы прежняя настройка вернётся. Продолжить?",
            L"Окна до края экрана",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES;
        return edge_ok;
    }
    void restore_edge(){
        indicators.clear();edge_active=false;edge_ok=false;
        if(!edge_mode.release()){local_error=E_FAIL;local_detail=L"Не удалось восстановить панель Windows. Повторная попытка при выходе.";}
    }
    void sync_edge(){
        if(applying)return;
        if(!session || session->phase()!=islands::Phase::active || settings.behavior.hide!=islands::edge){
            if(edge_active)restore_edge();return;
        }
        applying=true;
        if(!edge_active){
            const auto confirmed=confirm_edge();
            if(confirmed && edge_mode.acquire())edge_active=true;
            else{
                settings.behavior.hide=islands::stationary;load_options();layout();settings_changed();
                if(confirmed){local_error=E_FAIL;local_detail=L"Windows не подтвердила изменение автоскрытия. Режим отключён.";update_status();}
            }
        }else if(!islands::EdgeMode::enabled()){
            // Respect a change made in Windows settings while Stillbar is active.
            restore_edge();settings.behavior.hide=islands::stationary;load_options();layout();settings_changed();
        }
        applying=false;
    }
    void apply_shortcuts(){
        int key=0;
        for(const auto value:{settings.behavior.player_key,settings.behavior.profile_key}){
            ++key;UnregisterHotKey(window,key);if(!value)continue;
            const auto modifiers=HIBYTE(value);
            const auto flags=MOD_NOREPEAT|((modifiers&HOTKEYF_ALT)?MOD_ALT:0)|((modifiers&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((modifiers&HOTKEYF_SHIFT)?MOD_SHIFT:0);
            if(!(flags&(MOD_ALT|MOD_CONTROL)) || !RegisterHotKey(window,key,flags,LOBYTE(value))){
                local_error=HRESULT_FROM_WIN32(ERROR_HOTKEY_ALREADY_REGISTERED);local_detail=L"Выберите свободное сочетание с Ctrl или Alt.";update_status();
            }
        }
    }
    void choose_profile(unsigned index){
        settings.behavior.profile=index;load_options();layout();settings_changed();
    }
    void request_color(){
        if(wallpaper_request.valid() || wallpaper_rgb || settings.behavior.theme!=islands::wallpaper)return;
        wallpaper_request=std::async(std::launch::async,[]{
            const auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            auto result=islands::wallpaper_color();
            if(SUCCEEDED(hr))CoUninitialize();return result;
        });
    }
    void start_desktop(){
        islands::EdgeMode::repair();apply_shortcuts();request_color();
        shell_message=RegisterWindowMessageW(L"SHELLHOOK");RegisterShellHookWindow(window);
        brightness_event=RegisterPowerSettingNotification(window,&brightness_guid,DEVICE_NOTIFY_WINDOW_HANDLE);
        SetTimer(window,desktop_timer,200,nullptr);
    }
    void end_desktop(){
        KillTimer(window,desktop_timer);restore_edge();
        UnregisterHotKey(window,1);UnregisterHotKey(window,2);DeregisterShellHookWindow(window);
        if(brightness_event)UnregisterPowerSettingNotification(brightness_event);
    }
    islands::Settings effective(){
        auto value=settings;
        const auto foreground=GetForegroundWindow();
        if(!settings.rules[0]){last_window=nullptr;active_process.clear();}
        else if(foreground!=last_window){
            last_window=foreground;
            DWORD pid=0;GetWindowThreadProcessId(foreground,&pid);
            if(pid!=GetCurrentProcessId())active_process=islands::process_name(foreground);
        }
        active_profile=islands::rule_for(settings.rules,active_process,settings.behavior.profile);
        value.behavior.profile=active_profile;
        SYSTEM_POWER_STATUS power{};battery=GetSystemPowerStatus(&power) && power.ACLineStatus==0;
        SYSTEMTIME time{};GetLocalTime(&time);night=time.wHour<7 || time.wHour>=19;
        value.on_battery=battery;value.night=night;value.wallpaper_color=wallpaper_rgb;
        return value;
    }
    void apply_now(){
        request_color();
        if(!session || session->phase()!=islands::Phase::active)return;
        sync_edge();const auto current=effective();session->send(islands::Command::apply,&current);
    }
    void desktop_tick(){
        using namespace std::chrono_literals;
        if(applying)return;
        if(wallpaper_request.valid() && wallpaper_request.wait_for(0ms)==std::future_status::ready){
            wallpaper_rgb=wallpaper_request.get();InvalidateRect(demo,nullptr,FALSE);
            if(session && session->phase()==islands::Phase::active){
                auto current=effective();session->send(islands::Command::apply,&current);
            }
        }
        const auto now=GetTickCount64();
        if(startup.due(now))taskbar_ready(now,false);
        if(display_deadline && now>=display_deadline){
            const auto previous_windows=taskbar_windows;
            const auto previous_devices=monitors;
            display_deadline=0;refresh_monitors();load_options();layout();
            // Resolution changes can leave every taskbar intact. Its XAML
            // layout already follows the new size without another attachment.
            const bool changed=previous_windows!=taskbar_windows || previous_devices!=monitors;
            if(changed && startup.wanted() && session && session->phase()==islands::Phase::active){
                const auto result=session->stop();
                if(SUCCEEDED(result)){session.reset();enable_now();}
            }
        }
        const bool active=session && session->phase()==islands::Phase::active;
        const bool previewing=page==0 && IsWindowVisible(window) && !IsIconic(window);
        if(now>=preview_next_minute && IsWindowVisible(demo) && !IsIconic(window))
            InvalidateRect(demo,nullptr,FALSE);
        if(device_monitor.update(active || previewing?settings.behavior.devices:0,now)){
            events.live.batteries=device_monitor.levels;
            SetWindowTextW(battery_status,device_monitor.description.c_str());
            InvalidateRect(demo,nullptr,FALSE);
        }
        if(!active)return;
        auto* shared=session->shared();if(!shared)return;
        if(now-last_policy>400){
            last_policy=now;sync_edge();
            const auto before=std::make_tuple(active_profile,battery,night);auto current=effective();
            if(before!=std::make_tuple(active_profile,battery,night)){session->send(islands::Command::apply,&current);update_status();}
        }
        const auto& b=settings.behavior;
        const auto delta=InterlockedExchange(&shared->wheel_delta,0);
        const bool quiet=active_profile==islands::gaming || active_profile==islands::presentation;
        const bool watch_output=(b.devices&islands::audio_device)!=0;
        const bool output_known=events.last_device!=0;
        const auto previous_output=events.output_id;
        if((b.alerts && !quiet) || delta || b.hide==islands::separate || watch_output)
            events.sample(b.wheel?delta:0,b.alerts && !quiet,b.hide==islands::separate);
        if(watch_output && output_known && previous_output!=events.output_id)device_monitor.invalidate(true);
        if(quiet)events.live.until=0;
        if(InterlockedExchange(&shared->pause_completed,0)){
            sleep_index=0;SendMessageW(GetDlgItem(body,sleep_action),CB_SETCURSEL,0,0);events.notify(L"Таймер сна завершён");
        }
        const auto seq=shared->media_sequence;MemoryBarrier();
        wchar_t app[256]{},title[256]{},artist[256]{};
        wcsncpy_s(app,shared->current_app,_TRUNCATE);wcsncpy_s(title,shared->current_title,_TRUNCATE);wcsncpy_s(artist,shared->current_artist,_TRUNCATE);
        MemoryBarrier();
        if(!(seq&1) && seq==shared->media_sequence){
            if(InterlockedExchange(&shared->open_source,0) && !islands::open_playing_window(app,title))
                events.notify(L"Не удалось открыть источник");
            if(b.lyrics && !quiet)lyrics.update(artist,title,shared->position_ms,events.live);
            else{events.live.lyric[0]=events.live.next_lyric[0]=0;lyrics.track.clear();}
        }
        InterlockedIncrement(&shared->live_sequence);shared->live=events.live;MemoryBarrier();InterlockedIncrement(&shared->live_sequence);
        if(edge_active){
            auto display=settings;display.behavior.profile=active_profile;display.on_battery=battery;
            indicators.update(display,palette.dark,shared->progress,shared->accent);
        }
    }
    void transfer_theme(bool save){
        wchar_t file[1024]=L"Stillbar.ini";
        OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=window;dialog.lpstrFile=file;dialog.nMaxFile=ARRAYSIZE(file);
        dialog.lpstrFilter=L"Оформление Stillbar (*.ini)\0*.ini\0\0";dialog.lpstrDefExt=L"ini";
        dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(save?!GetSaveFileNameW(&dialog):!GetOpenFileNameW(&dialog))return;
        if(save){
            if(!islands::save_settings(settings,file,true))MessageBoxW(window,L"Не удалось записать файл.",L"Stillbar",MB_ICONERROR);
            return;
        }
        if(!GetPrivateProfileIntW(L"Appearance",L"AppsWidth",0,file)){
            MessageBoxW(window,L"Файл не содержит оформления Stillbar.",L"Stillbar",MB_ICONERROR);return;
        }
        auto imported=islands::load_settings(file,true);
        auto options=settings.behavior;
        const auto& look=imported.behavior;
        options.theme=look.theme;options.shadow=look.shadow;options.glint=look.glint;options.tint=look.tint;options.color=look.color;options.spectrum=look.spectrum;
        imported.behavior=options;imported.mode=settings.mode;
        wcscpy_s(imported.rules,settings.rules);wcscpy_s(imported.player_device,settings.player_device);wcscpy_s(imported.preferred,settings.preferred);
        std::copy(std::begin(settings.displays),std::end(settings.displays),std::begin(imported.displays));
        if(islands::save_settings(imported))reload_settings();
        else MessageBoxW(window,L"Не удалось сохранить оформление.",L"Stillbar",MB_ICONERROR);
    }
    void option_action(int id){
        if(id==import_theme || id==export_theme){transfer_theme(id==export_theme);return;}
        if(id==lyrics_folder){
            const auto path=islands::lyrics_path();std::error_code err;std::filesystem::create_directories(path,err);
            if(!err)ShellExecuteW(window,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            return;
        }
        if(id==sleep_action || id==pin_source){
            auto* shared=session && session->phase()==islands::Phase::active?session->shared():nullptr;
            const auto selection=SendMessageW(GetDlgItem(body,sleep_action),CB_GETCURSEL,0,0);
            if(!shared || (id==pin_source && !shared->current_app[0]) || (id==sleep_action && selection==1 && shared->progress<0)){
                MessageBoxW(window,L"Включите Stillbar и запустите трек. Для остановки в конце нужна известная длительность.",L"Stillbar",MB_ICONINFORMATION);
                load_options();return;
            }
            if(id==sleep_action){
                constexpr int minutes[]{0,1,15,30,60};
                if(selection<0 || selection>4)return;
                sleep_index=static_cast<int>(selection);shared->media_request.position=minutes[selection];session->send(islands::Command::sleep_timer);return;
            }
            wcsncpy_s(settings.preferred,shared->current_app,_TRUNCATE);
        }
        if(id==forget_source)settings.preferred[0]=0;
        if(id==reset_positions){settings.behavior.left=settings.behavior.right=0;settings.behavior.center=50;}
        load_options();settings_changed();
    }
