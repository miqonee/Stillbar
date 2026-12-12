    islands::modern::Palette palette=islands::modern::Palette::system();
    HWND body=nullptr,apps_auto=nullptr,about=nullptr,about_hint=nullptr,folder=nullptr,advanced_hint=nullptr,mode_link=nullptr;
    struct Placement{HWND window;int x,y,width,height;};
    std::vector<Placement> placements;
    std::array<HWND,8> navigation{};
    HWND browser_label=nullptr,browser_hint=nullptr,browser_connect=nullptr,browser_check=nullptr,browser_disable=nullptr;
    HWND browser_folder=nullptr,browser_steps=nullptr,browser_address=nullptr,browser_intro=nullptr,browser_location=nullptr,browser_note=nullptr;
    HWND settings_location=nullptr,settings_note=nullptr,settings_import=nullptr,copied_field=nullptr;
    HWND update_hint=nullptr,update_action=nullptr,release_notes=nullptr,quick_update=nullptr;
    islands::updates::Job updates;
    std::optional<islands::updates::Release> available;
    std::wstring last_notified;
    std::wstring browser_error,browser_feedback;
    ULONGLONG browser_open_until=0;
    ULONGLONG browser_feedback_until=0;
    HFONT symbols=nullptr;
    HBRUSH background_brush=nullptr,card_brush=nullptr;
    int page=0,scroll=0,body_height=0,body_width=640,extent=0;
    bool arranging=false;
    std::vector<RECT> cards;

    std::wstring version_text()const{const std::string value=STILLBAR_VERSION_STRING;return {value.begin(),value.end()};}
    void theme(){
        palette=islands::modern::Palette::system();
        if(background_brush)DeleteObject(background_brush);if(card_brush)DeleteObject(card_brush);
        background_brush=CreateSolidBrush(palette.background);card_brush=CreateSolidBrush(palette.card);
        const BOOL dark=palette.dark;DwmSetWindowAttribute(window,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
        const DWM_SYSTEMBACKDROP_TYPE backdrop=DWMSBT_MAINWINDOW;DwmSetWindowAttribute(window,DWMWA_SYSTEMBACKDROP_TYPE,&backdrop,sizeof(backdrop));
        if(body)SetWindowTheme(body,palette.dark?L"DarkMode_Explorer":L"Explorer",nullptr);
        if(body)for(auto child=GetWindow(body,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))SetWindowTheme(child,palette.dark?L"DarkMode_Explorer":L"Explorer",nullptr);
        InvalidateRect(window,nullptr,TRUE);if(body)InvalidateRect(body,nullptr,TRUE);
    }
    void update_fonts(){
        const auto old_font=font,old_title=title_font,old_symbols=symbols;
        font=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        title_font=CreateFontW(-MulDiv(18,dpi,72),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        symbols=CreateFontW(-px(17),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe Fluent Icons");
        EnumChildWindows(window,[](HWND child,LPARAM value)->BOOL{SendMessageW(child,WM_SETFONT,static_cast<WPARAM>(value),TRUE);return TRUE;},reinterpret_cast<LPARAM>(font));
        if(title_label)SendMessageW(title_label,WM_SETFONT,reinterpret_cast<WPARAM>(title_font),TRUE);if(about)SendMessageW(about,WM_SETFONT,reinterpret_cast<WPARAM>(title_font),TRUE);
        if(old_font)DeleteObject(old_font);if(old_title)DeleteObject(old_title);if(old_symbols)DeleteObject(old_symbols);
    }
    void create_controls(){
        const auto instance=GetModuleHandleW(nullptr);dpi=GetDpiForWindow(window);
        update_fonts();
        icon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_STILLBAR),IMAGE_ICON,GetSystemMetricsForDpi(SM_CXICON,dpi),GetSystemMetricsForDpi(SM_CYICON,dpi),0));
        small_icon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_STILLBAR),IMAGE_ICON,GetSystemMetricsForDpi(SM_CXSMICON,dpi),GetSystemMetricsForDpi(SM_CYSMICON,dpi),0));
        SendMessageW(window,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));SendMessageW(window,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(small_icon));
        title_label=control(L"STATIC",L"Панель задач",SS_LEFT,50,false);SendMessageW(title_label,WM_SETFONT,reinterpret_cast<WPARAM>(title_font),TRUE);
        subtitle=control(L"STATIC",L"",SS_LEFT,51,false);status=control(L"STATIC",L"",SS_LEFT,20,false);
        close_hint=control(L"STATIC",L"Изменения сохраняются автоматически",SS_LEFT,41,false);
        enable=control(L"BUTTON",L"Включить",BS_OWNERDRAW|WS_TABSTOP,enable_id,false);disable=control(L"BUTTON",L"Выключить",BS_OWNERDRAW|WS_TABSTOP,disable_id,false);
        const wchar_t* names[]{L"Панель задач",L"Островки",L"Карточка плеера",L"Программа",L"Браузеры",L"Автоскрытие",L"Эффекты",L"Профили"};for(int index=0;index<8;++index)navigation[index]=control(L"BUTTON",names[index],BS_OWNERDRAW|WS_TABSTOP,60+index,false);
        control(L"BUTTON",L"Завершить работу",BS_OWNERDRAW|WS_TABSTOP,exit_id,false);
        quick_update=control(L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,88,false);
        ShowWindow(quick_update,SW_HIDE);
        WNDCLASSW type{};type.hInstance=instance;type.lpfnWndProc=page_proc;type.lpszClassName=L"Stillbar.SettingsPage";type.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&type);
        body=CreateWindowExW(WS_EX_CONTROLPARENT,type.lpszClassName,L"Параметры",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_VSCROLL,0,0,0,0,window,nullptr,instance,this);
        mode_label=control(L"STATIC",L"Режим панели",SS_LEFT,40);mode=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,mode_id);
        SendMessageW(mode,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Только плеер — штатная панель"));SendMessageW(mode,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Три плавающих островка"));SendMessageW(mode,CB_SETCURSEL,settings.mode==islands::AppearanceMode::islands?1:0,0);
        compact=control(L"BUTTON",L"Тонкий фон штатной панели",BS_AUTOCHECKBOX|WS_TABSTOP,compact_id);outline=control(L"BUTTON",L"Рамка плеера на штатной панели",BS_AUTOCHECKBOX|WS_TABSTOP,outline_id);
        advanced=control(L"BUTTON",L"Отдельное оформление островков",BS_AUTOCHECKBOX|WS_TABSTOP,advanced_id);
        advanced_hint=control(L"STATIC",L"",SS_LEFT,74);mode_link=control(L"BUTTON",L"Перейти к выбору режима",BS_OWNERDRAW|WS_TABSTOP,73);
        apps_auto=control(L"BUTTON",L"Автоматическая ширина по значкам приложений",BS_AUTOCHECKBOX|WS_TABSTOP,58);
        page_hint=control(L"STATIC",L"",SS_LEFT,52);popup_hint=control(L"STATIC",L"Для предпросмотра запустите музыку. Карточка остаётся открытой при настройке.",SS_LEFT,53);
        slider(0,L"Скругление панели",0,24,static_cast<int>(settings.radius));slider(1,L"Отступ от края экрана",0,16,static_cast<int>(settings.inset));slider(2,L"Непрозрачность заливки",0,100,islands::opacity_percent(settings.opacity));slider(3,L"Плавность движения",0,400,settings.animation_ms);
        for(int index=0;index<3;++index){const wchar_t* labels[]{L"Плеер",L"Приложения",L"Системный трей"};island_labels[index]=control(L"STATIC",labels[index],SS_LEFT,30+index);slider(4+index,L"Радиус",0,24,static_cast<int>(settings.radii[index]));slider(7+index,L"Заливка",0,100,islands::opacity_percent(settings.opacities[index]));}
        slider(10,L"Сила размытия",0,48,settings.popup_blur);slider(11,L"Скругление карточки",0,24,static_cast<int>(settings.popup_radius));slider(12,L"Непрозрачность заливки",0,100,islands::opacity_percent(settings.popup_opacity));
        slider(13,L"Сила размытия островков",0,48,settings.island_blur);slider(14,L"Отступ карточки от панели задач",0,48,static_cast<int>(settings.popup_gap));slider(15,L"Фиксированная ширина блока приложений",200,1200,static_cast<int>(settings.apps_width));
        preview=control(L"BUTTON",L"Показать карточку",BS_OWNERDRAW|WS_TABSTOP,preview_id);popup_outline=control(L"BUTTON",L"Тонкая рамка вокруг карточки",BS_AUTOCHECKBOX|WS_TABSTOP,popup_outline_id);
        visualizer=control(L"BUTTON",L"Визуализация звука",BS_AUTOCHECKBOX|WS_TABSTOP,visualizer_id);visualizer_hint=control(L"STATIC",L"Цвет берётся из обложки. Реагирует на громкость Windows.",SS_LEFT,56);
        autostart=control(L"BUTTON",L"Запускать при входе в Windows",BS_AUTOCHECKBOX|WS_TABSTOP,autostart_id);
        const auto version=L"Stillbar "+version_text();about=control(L"STATIC",version.c_str(),SS_LEFT,70);SendMessageW(about,WM_SETFONT,reinterpret_cast<WPARAM>(title_font),TRUE);
        const auto info=environment.describe()+L"\r\nИзменения снимаются при завершении программы.";about_hint=control(L"STATIC",info.c_str(),SS_LEFT,71);folder=control(L"BUTTON",L"Открыть папку программы",BS_OWNERDRAW|WS_TABSTOP,72);
        browser_label=control(L"STATIC",L"",SS_LEFT,78);browser_hint=control(L"STATIC",L"",SS_LEFT,79);
        browser_connect=control(L"BUTTON",L"Подключить Яндекс Браузер",BS_OWNERDRAW|WS_TABSTOP,75);browser_check=control(L"BUTTON",L"Проверить связь",BS_OWNERDRAW|WS_TABSTOP,76);browser_disable=control(L"BUTTON",L"Отключить",BS_OWNERDRAW|WS_TABSTOP,77);
        browser_intro=control(L"STATIC",L"",SS_LEFT,80);
        browser_address=control(L"BUTTON",islands::browser::extensions_url,BS_OWNERDRAW|WS_TABSTOP,islands::modern::address_copy_id);
        browser_folder=control(L"BUTTON",L"Открыть папку",BS_OWNERDRAW|WS_TABSTOP,81);
        browser_steps=control(L"STATIC",L"",SS_LEFT,82);
        browser_location=control(L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,islands::modern::extension_copy_id);
        browser_note=control(L"STATIC",L"",SS_LEFT,84);
        settings_note=control(L"STATIC",L"Файл настроек · Нажмите на путь, чтобы скопировать",SS_LEFT,91);
        settings_location=control(L"BUTTON",islands::config_path().c_str(),BS_OWNERDRAW|WS_TABSTOP,islands::modern::settings_copy_id);
        settings_import=control(L"BUTTON",L"Импорт из INI…",BS_OWNERDRAW|WS_TABSTOP,92);
        update_action=control(L"BUTTON",L"Проверить обновления",BS_OWNERDRAW|WS_TABSTOP,85);
        release_notes=control(L"BUTTON",L"Релизы на GitHub",BS_OWNERDRAW|WS_TABSTOP,86);
        update_hint=control(L"STATIC",L"Обновления из GitHub Releases",SS_LEFT,87);
        SendMessageW(compact,BM_SETCHECK,settings.compact_background?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(outline,BM_SETCHECK,settings.player_outline?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(advanced,BM_SETCHECK,settings.advanced?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(apps_auto,BM_SETCHECK,settings.apps_autosize?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(popup_outline,BM_SETCHECK,settings.popup_outline?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(visualizer,BM_SETCHECK,settings.popup_visualizer?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(autostart,BM_SETCHECK,islands::autostart_enabled()?BST_CHECKED:BST_UNCHECKED,0);
        create_options();
        for(auto child=GetWindow(body,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))
            if(!islands::window_class_is(child,HOTKEY_CLASSW) && !islands::window_class_is(child,L"EDIT"))SetWindowSubclass(child,islands::modern::control_paint,1,reinterpret_cast<DWORD_PTR>(&palette));
        for(const auto item:navigation)SetWindowSubclass(item,islands::modern::control_paint,1,reinterpret_cast<DWORD_PTR>(&palette));
        for(const auto item:{enable,disable,quick_update,GetDlgItem(window,exit_id)})SetWindowSubclass(item,islands::modern::control_paint,1,reinterpret_cast<DWORD_PTR>(&palette));
        theme();update_values();layout(true);SendMessageW(window,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS),0);update_status();
    }
    void show(HWND handle,int x,int y,int width,int height){placements.push_back({handle,x,y,width,height});}
    void card(int top,int height){cards.push_back({8,top,body_width-14,top+height});}
    void row(int index,int top){const int width=body_width-58;show(sliders[index].label,24,top,width-88,22);show(sliders[index].value,body_width-110,top,72,22);show(sliders[index].track,18,top+23,width+10,30);}
    void place_content(bool order=false){
        auto batch=BeginDeferWindowPos(static_cast<int>(placements.size()));
        HWND previous=HWND_TOP;
        for(const auto& item:placements){
            if(!batch)break;
            batch=DeferWindowPos(batch,item.window,order?previous:nullptr,px(item.x),px(item.y-scroll),px(item.width),px(item.height),(order?0:SWP_NOZORDER)|SWP_NOACTIVATE|SWP_NOCOPYBITS|SWP_SHOWWINDOW);previous=item.window;
        }
        if(batch)EndDeferWindowPos(batch);else for(const auto& item:placements){move(item.window,item.x,item.y,item.width,item.height);ShowWindow(item.window,SW_SHOW);}
        RedrawWindow(body,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    void layout(bool resize=false){
        if(arranging)return;arranging=true;
        if(resize){const auto path=islands::config_path();const int saved_width=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Window",L"Width",900,path.c_str())),720,1600),saved_height=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Window",L"Height",710,path.c_str())),520,1200);RECT desired_bounds{0,0,px(saved_width),px(saved_height)};AdjustWindowRectExForDpi(&desired_bounds,static_cast<DWORD>(GetWindowLongPtrW(window,GWL_STYLE)),FALSE,0,dpi);RECT current{};GetWindowRect(window,&current);MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor);const int width=std::min(desired_bounds.right-desired_bounds.left,monitor.rcWork.right-monitor.rcWork.left),height=std::min(desired_bounds.bottom-desired_bounds.top,monitor.rcWork.bottom-monitor.rcWork.top);const int left=std::clamp(current.left,monitor.rcWork.left,monitor.rcWork.right-width),top=std::clamp(current.top,monitor.rcWork.top,monitor.rcWork.bottom-height);SetWindowPos(window,nullptr,left,top,width,height,SWP_NOZORDER|SWP_NOACTIVATE);}
        RECT client{};GetClientRect(window,&client);const int width=MulDiv(client.right,96,dpi),height=MulDiv(client.bottom,96,dpi),side=width<820?184:216;body_height=std::max(160,height-174);const int pane_width=std::min(960,std::max(320,width-side-24));
        move(title_label,side+28,20,pane_width-168,38);move(subtitle,side+28,62,pane_width-52,26);move(enable,side+pane_width-124,24,122,34);move(disable,side+pane_width-124,24,122,34);
        move(body,side+12,100,pane_width,body_height);RECT content{};GetClientRect(body,&content);body_width=MulDiv(content.right,96,dpi);
        move(status,side+28,height-65,pane_width-52,40);move(close_hint,side+28,height-25,pane_width-52,20);
        const bool show_update=available && page!=3 && height>=500;
        const int gap=std::clamp((height-(show_update?212:164))/8,35,48);
        for(int index=0;index<8;++index)move(navigation[index],12,100+index*gap,side-24,gap-5);
        move(GetDlgItem(window,exit_id),16,height-54,side-32,34);
        move(quick_update,12,height-104,side-24,38);
        ShowWindow(quick_update,show_update?SW_SHOWNA:SW_HIDE);
        placements.clear();cards.clear();
        const wchar_t* titles[]{L"Панель задач",L"Островки",L"Карточка плеера",L"Программа",L"Браузеры",L"Автоскрытие",L"Эффекты",L"Профили"};const wchar_t* descriptions[]{L"Режим, размеры и движение панели",L"Общее или отдельное оформление островков",L"Внешний вид и живой предпросмотр",L"Запуск, версия и расположение программы",L"Дополнительная интеграция медиа",L"Показ островков и индикаторы у края экрана",L"Темы, движение и положение островков",L"Сценарии, сочетания клавиш и экраны"};SetWindowTextW(title_label,titles[page]);SetWindowTextW(subtitle,descriptions[page]);
        const bool islands=settings.mode==islands::AppearanceMode::islands;
        if(page==0){
            card(0,110);show(mode_label,24,16,260,22);show(mode,24,46,body_width-62,170);show(page_hint,24,80,body_width-62,22);SetWindowTextW(page_hint,islands?L"Плеер, приложения и трей размещаются отдельно.":L"Материал штатной панели остаётся под управлением Windows.");
            const bool common_radius=!islands || !settings.advanced;
            const int size_height=common_radius?174:122;card(124,size_height);int y=138;if(common_radius){row(0,y);y+=52;}row(1,y);row(3,y+52);
            const int top=124+size_height+14;
            if(islands){
                card(top,settings.apps_autosize?102:164);show(apps_auto,24,top+16,body_width-62,28);show(advanced_hint,24,top+54,body_width-62,38);
                SetWindowTextW(advanced_hint,settings.apps_autosize?L"Ширина подстраивается под количество значков приложений.":L"Ширина задана вручную. При нехватке места Windows покажет переполнение.");
                if(!settings.apps_autosize)row(15,top+104);extent=top+(settings.apps_autosize?118:180);
            }else{card(top,124);show(compact,24,top+18,body_width-62,28);show(outline,24,top+64,body_width-62,28);extent=top+140;}
        }else if(page==1){
            if(!islands){
                card(0,170);show(mode_label,24,18,body_width-62,24);SetWindowTextW(mode_label,L"Сейчас включён режим «Только плеер»");
                show(page_hint,24,54,body_width-62,46);SetWindowTextW(page_hint,L"Для оформления островков выберите режим «Три плавающих островка» на странице панели задач.");show(mode_link,24,114,260,34);extent=186;
            }else{
                const int common_height=settings.advanced?102:154;card(0,common_height);
                if(!settings.advanced)row(2,14);row(13,settings.advanced?14:66);
                show(page_hint,24,common_height-32,body_width-62,24);SetWindowTextW(page_hint,settings.advanced?L"Размытие применяется ко всем трём островкам.":L"Заливка и размытие общие для всех островков.");
                const int toggle_top=common_height+14;card(toggle_top,88);show(advanced,24,toggle_top+14,body_width-62,28);show(advanced_hint,24,toggle_top+49,body_width-62,30);
                SetWindowTextW(advanced_hint,settings.advanced?L"Для каждого островка доступны свой радиус и заливка.":L"Выключено — используются общие радиус и заливка.");extent=toggle_top+104;
                if(settings.advanced){
                    const int start=toggle_top+102;
                    for(int index=0;index<3;++index){const int top=start+index*108;card(top,96);show(island_labels[index],24,top+12,body_width-62,22);const int part=(body_width-72)/2;
                        for(int column=0;column<2;++column){const int slot=(column?7:4)+index,x=24+column*(part+16);show(sliders[slot].label,x,top+40,part-55,20);show(sliders[slot].value,x+part-54,top+40,54,20);show(sliders[slot].track,x-5,top+62,part+8,28);}
                    }extent=start+318;
                }
            }
        }else if(page==2){
            card(0,102);show(preview,24,15,212,34);show(popup_hint,24,59,body_width-62,36);
            card(116,272);row(10,130);row(12,182);row(11,234);row(14,286);show(popup_outline,24,346,body_width-62,26);
            card(402,110);show(visualizer,24,416,body_width-62,28);show(visualizer_hint,24,453,body_width-62,46);extent=528;
        }else if(page==3){
            const int w=body_width-60;
            card(0,216);show(about,24,16,w,36);show(about_hint,24,58,w,48);
            show(update_hint,24,110,w,48);show(update_action,24,163,224,36);
            show(release_notes,260,163,178,36);
            card(230,188);show(autostart,24,246,w,28);show(settings_note,24,285,w,24);
            show(settings_location,24,313,w,38);show(folder,24,365,238,36);show(settings_import,274,365,164,36);extent=434;
        }else if(page==4){
            const int w=body_width-60;
            card(0,148);show(browser_label,24,16,w,25);show(browser_hint,24,47,w,46);
            show(browser_connect,24,96,260,36);show(browser_check,296,96,142,36);
            card(162,216);show(browser_intro,24,177,w,23);show(browser_address,24,205,w,38);
            show(browser_steps,24,253,w,65);show(browser_location,24,324,w,38);
            card(392,124);show(browser_note,24,408,w,46);show(browser_folder,24,464,166,36);
            show(browser_disable,202,464,152,36);extent=532;
        }
        layout_options();
        if(page==4 && IsWindowVisible(window))SetTimer(window,browser_timer,2000,nullptr);else KillTimer(window,browser_timer);if(page==4)browser_status();
        if(page==0)SetWindowTextW(mode_label,L"Режим панели");
        scroll=std::clamp(scroll,0,std::max(0,extent-body_height));
        SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,extent-1,static_cast<UINT>(body_height),scroll,0};SetScrollInfo(body,SB_VERT,&info,TRUE);
        GetClientRect(body,&content);if(MulDiv(content.right,96,dpi)!=body_width){arranging=false;layout(false);return;}
        std::array<bool,1024> visible{};for(const auto& item:placements){const int id=GetDlgCtrlID(item.window);if(id>=0 && id<static_cast<int>(visible.size()))visible[id]=true;}
        for(auto child=GetWindow(body,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){const int id=GetDlgCtrlID(child);if(id<0 || id>=static_cast<int>(visible.size()) || !visible[id])ShowWindow(child,SW_HIDE);}
        place_content(true);InvalidateRect(window,nullptr,FALSE);for(const auto item:navigation)InvalidateRect(item,nullptr,FALSE);arranging=false;
    }
    ULONGLONG checked_at=0;
    void check_if_due(){
        if(!checked_at || GetTickCount64()-checked_at>=release_interval_ms)check_for_updates();
    }
    bool start_job(std::optional<islands::updates::Release> download){
        if(updates.busy())return false;
        if(!SetTimer(window,update_timer,150,nullptr) || !updates.start(std::move(download))){
            KillTimer(window,update_timer);
            SetWindowTextW(update_hint,L"Не удалось начать обновление. Попробуйте ещё раз.");return false;
        }
        EnableWindow(update_action,FALSE);
        EnableWindow(quick_update,FALSE);
        return true;
    }
    void check_for_updates(){
        if(updates.busy())return;
        checked_at=GetTickCount64();
        SetTimer(window,release_timer,release_interval_ms,nullptr);
        // Automatic checks may discover a newer release, never download one.
        if(!start_job(std::nullopt))return;
        SetWindowTextW(update_action,L"Проверяю…");
        SetWindowTextW(update_hint,L"Проверяю стабильные релизы на GitHub…");
    }
    void install_update(){
        if(!available || updates.busy())return;
        if(!flush_settings()){
            show_updates();
            SetWindowTextW(update_hint,L"Не удалось сохранить настройки. Проверьте доступ к папке Stillbar и повторите обновление.");
            return;
        }
        if(start_job(available)){
            EnableWindow(settings_import,FALSE);
            SetWindowTextW(update_action,L"Загрузка…");
            SetWindowTextW(update_hint,L"Скачиваю установщик и проверяю SHA-256…");
        }
        show_updates();
    }
    void finish_update(){
        auto result=updates.take();
        if(!result)return;
        KillTimer(window,update_timer);
        if(!result->installer.empty() && result->available){
            SetWindowTextW(update_action,L"Установка…");
            SetWindowTextW(update_hint,L"Подготавливаю перезапуск Stillbar. Настройки сохранятся.");
            UpdateWindow(update_action);UpdateWindow(update_hint);
            const auto directory=std::filesystem::path(islands::program_path()).parent_path();
            const bool resume=wanted && session && session->phase()!=islands::Phase::failed;
            if(!flush_settings()){
                result->message=L"Настройки не сохранены. Проверьте доступ к папке Stillbar и повторите обновление.";
            }else if(session && FAILED(session->stop())){
                result->message=L"Не удалось освободить панель задач. Закройте Stillbar и повторите попытку.";
            }else{
                session.reset();wanted=false;restore_edge();
                if(islands::updates::launch(*result->available,result->installer,directory,resume)){
                    DestroyWindow(window);return;
                }
                if(resume)enable_now();
                result->message=L"Не удалось проверить или запустить установщик. Текущая версия сохранена.";
            }
        }
        available=std::move(result->available);
        EnableWindow(update_action,TRUE);EnableWindow(quick_update,TRUE);EnableWindow(settings_import,TRUE);
        const auto label=available?L"Обновить до "+available->tag.substr(1):std::wstring(L"Проверить обновления");
        SetWindowTextW(update_action,label.c_str());
        SetWindowTextW(quick_update,label.c_str());
        SetWindowTextW(update_hint,result->message.c_str());
        SetWindowTextW(navigation[3],available?L"Программа •":L"Программа");
        const bool notify=available && available->tag!=last_notified && (!IsWindowVisible(window) || IsIconic(window));
        if(available)last_notified=available->tag;
        tray(NIM_MODIFY,notify);
        layout();
    }
    void browser_notice(std::wstring text){
        browser_feedback=std::move(text);browser_feedback_until=GetTickCount64()+5000;
    }
    bool browser_folder_ready()const{
        const auto path=islands::browser::extension_path();
        return !path.empty() && islands::browser::prepared() &&
            GetFileAttributesW((path/L"manifest.json").c_str())!=INVALID_FILE_ATTRIBUTES;
    }
    void browser_status(){
        namespace browser=islands::browser;
        if(!browser_label)return;
        const bool prepared=browser::prepared();
        const bool connected=prepared && browser::connected();
        const bool published=browser::store_available();
        const auto extension=browser::extension_path();
        const bool ready=browser_folder_ready();
        if(browser_open_until){
            if(browser::event_signalled(L"Local\\Stillbar.Yandex.ExtensionsOpened.v1")){
                browser_open_until=0;browser_notice(L"Яндекс открыл страницу расширений.");
            }else if(browser::event_signalled(L"Local\\Stillbar.Yandex.ExtensionsFailed.v1") || GetTickCount64()>=browser_open_until){
                browser_open_until=0;browser_error=L"Яндекс не ответил. Нажмите на адрес ниже и вставьте его в Яндекс.";
            }
        }
        const auto label=connected?L"Яндекс Браузер  ·  Подключено":prepared?
            L"Яндекс Браузер  ·  Ожидаю расширение":L"Яндекс Браузер  ·  Не подключено";
        std::wstring hint;
        if(!browser_error.empty())hint=browser_error;
        else if(browser_open_until)hint=L"Жду ответа Яндекса…";
        else if(browser_feedback_until>GetTickCount64())hint=browser_feedback;
        else if(connected)hint=L"Stillbar Media на связи. Включите плеер вверху окна и запустите видео или музыку.";
        else if(published)hint=L"Откройте каталог Opera Add-ons в Яндексе и подтвердите добавление Stillbar Media.";
        else if(ready)hint=L"Файлы готовы. Нажмите на адрес или путь ниже, чтобы скопировать.";
        else hint=L"Stillbar Media входит в комплект. Подготовьте подключение, затем добавьте расширение в Яндексе.";
        SetWindowTextW(browser_label,label);SetWindowTextW(browser_hint,hint.c_str());
        SetWindowTextW(browser_connect,connected?L"Открыть страницу расширений":published?
            L"Установить из Opera Add-ons":ready?L"Скопировать адрес":L"Подготовить подключение");
        EnableWindow(browser_connect,!browser_open_until);
        EnableWindow(browser_disable,prepared);
        EnableWindow(browser_folder,ready);
        SetWindowTextW(browser_intro,connected?L"Страница расширений · Нажмите для копирования":
            L"1. Нажмите на адрес и вставьте его в Яндекс.");
        SetWindowTextW(browser_steps,connected?
            L"После установки обновите вкладку с плеером. Для копирования пути нажмите на папку ниже.":
            L"2. Включите «Режим разработчика» и нажмите «Загрузить распакованное расширение».\r\n3. Нажмите на путь и вставьте его в поле выбора папки.");
        SetWindowTextW(browser_location,ready?extension.c_str():L"Подготовить папку и скопировать путь");
        SetWindowTextW(browser_note,L"Установка из папки работает в режиме разработчика. Если Яндекс отключит расширение при запуске, нажмите «Включить».");
    }
    bool prepare_local(){
        namespace browser=islands::browser;
        const auto directory=std::filesystem::path(islands::program_path()).parent_path();
        const auto manifest=browser::manifest_path();
        if(browser::prepared_at(manifest) && browser::owned_by(manifest,directory) &&
           !browser::uses_store(manifest) && GetFileAttributesW(manifest.c_str())!=INVALID_FILE_ATTRIBUTES &&
           GetFileAttributesW((browser::extension_path()/L"manifest.json").c_str())!=INVALID_FILE_ATTRIBUTES)return true;
        const auto result=browser::prepare(directory);
        if(result==ERROR_SUCCESS)return true;
        browser_error=L"Не удалось подготовить файлы ("+std::to_wstring(result)+L"). Проверьте комплект Stillbar.";
        return false;
    }
    void prepare_browser(){
        namespace browser=islands::browser;
        browser_error.clear();
        if(browser::prepared() && browser::connected()){
            if(browser::open_extension_page(window))browser_open_until=GetTickCount64()+6000;
            else browser_error=L"Нажмите на адрес ниже и вставьте его в Яндекс.";
        }else if(browser::store_available()){
            const auto directory=std::filesystem::path(islands::program_path()).parent_path();
            if(browser::prepare_store(directory)!=ERROR_SUCCESS)browser_error=L"Не удалось подготовить компонент. Проверьте файлы Stillbar.";
            else if(!browser::open_store(window))browser_error=L"Не удалось открыть каталог. Проверьте установку Яндекс Браузера.";
        }else if(browser_folder_ready() || prepare_local()){copy_path(browser_address);return;}
        browser_status();
    }
    void clear_copy_feedback(){
        KillTimer(window,copy_timer);
        if(!copied_field)return;
        RemovePropW(copied_field,L"Stillbar.Copied");
        InvalidateRect(copied_field,nullptr,FALSE);
        if(copied_field==settings_location)SetWindowTextW(settings_note,L"Файл настроек · Нажмите на путь, чтобы скопировать");
        copied_field=nullptr;
    }
    void copy_path(HWND field){
        namespace browser=islands::browser;
        clear_copy_feedback();
        const bool config=field==settings_location,address=field==browser_address;
        if(!config){
            browser_error.clear();browser_feedback_until=0;browser_open_until=0;
            if(!address && !browser_folder_ready() && !prepare_local()){browser_status();return;}
        }
        const std::wstring text=config?islands::config_path():address?browser::extensions_url:browser::extension_path().wstring();
        const bool copied=browser::copy_text(window,text);
        if(copied)SetPropW(field,L"Stillbar.Copied",field);
        copied_field=field;
        InvalidateRect(field,nullptr,FALSE);
        SetTimer(window,copy_timer,3500,nullptr);
        constexpr auto error=L"Буфер обмена недоступен. Нажмите ещё раз.";
        if(config)SetWindowTextW(settings_note,copied?L"Путь к файлу настроек скопирован.":error);
        else{
            if(copied)browser_notice(address?L"Адрес скопирован. В Яндексе нажмите Ctrl+L, Ctrl+V и Enter.":
                L"Путь скопирован. Нажмите Ctrl+V в окне выбора папки Яндекса.");
            else browser_error=error;
            browser_status();
        }
    }
    void show_browser_folder(){
        browser_error.clear();
        const auto path=islands::browser::extension_path();
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            browser_error=L"Не удалось открыть папку. Подготовьте подключение повторно.";
        browser_status();
    }
    void disable_browser(){
        browser_open_until=0;browser_feedback_until=0;browser_error.clear();
        const auto result=islands::browser::disable();
        if(result!=ERROR_SUCCESS && result!=ERROR_FILE_NOT_FOUND)browser_error=L"Не удалось отключить компонент ("+std::to_wstring(result)+L").";
        browser_status();
    }
    void scroll_page(int action,int wheel=0){
        int value=scroll;if(wheel)value-=wheel*48/WHEEL_DELTA;else switch(action){case SB_LINEUP:value-=32;break;case SB_LINEDOWN:value+=32;break;case SB_PAGEUP:value-=body_height-32;break;case SB_PAGEDOWN:value+=body_height-32;break;case SB_TOP:value=0;break;case SB_BOTTOM:value=extent;break;case SB_THUMBTRACK:{SCROLLINFO info{sizeof(info),SIF_TRACKPOS};GetScrollInfo(body,SB_VERT,&info);value=info.nTrackPos;break;}default:return;}
        value=std::clamp(value,0,std::max(0,extent-body_height));if(value==scroll)return;scroll=value;SetScrollPos(body,SB_VERT,scroll,TRUE);place_content();
    }
    bool appearance_pending=false,size_pending=false;
    bool flush_settings(){
        if(!dirty && !appearance_pending && !size_pending)return true;
        save_pending();
        if(size_pending)save_window_size();
        update_status();
        return !appearance_pending && !size_pending;
    }
    void save_window_size(){
        if(IsZoomed(window) || IsIconic(window))return;
        RECT rect{};GetClientRect(window,&rect);const auto path=islands::config_path();
        const auto width=std::to_wstring(MulDiv(rect.right,96,dpi)),height=std::to_wstring(MulDiv(rect.bottom,96,dpi));
        size_pending=!WritePrivateProfileStringW(L"Window",L"Width",width.c_str(),path.c_str()) ||
                     !WritePrivateProfileStringW(L"Window",L"Height",height.c_str(),path.c_str());
    }
    void import_settings(){
        if(!IsWindowEnabled(settings_import))return;
        clear_copy_feedback();
        if(!flush_settings()){
            SetWindowTextW(settings_note,L"Сначала сохраните текущие настройки. Проверьте доступ к папке.");
            return;
        }
        const auto current=std::filesystem::path(islands::config_path());
        const auto directory=current.parent_path();
        wchar_t file[32768]{};
        OPENFILENAMEW picker{sizeof(picker)};
        picker.hwndOwner=window;picker.lpstrFile=file;picker.nMaxFile=ARRAYSIZE(file);
        picker.lpstrFilter=L"Настройки Stillbar (*.ini)\0*.ini\0";
        picker.lpstrInitialDir=directory.c_str();
        picker.lpstrTitle=L"Выберите файл настроек Stillbar";
        picker.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
        if(!GetOpenFileNameW(&picker))return;
        if(!_wcsicmp(file,current.c_str())){SetWindowTextW(settings_note,L"Этот файл уже используется.");return;}
        if(GetFileAttributesW(current.c_str())!=INVALID_FILE_ATTRIBUTES &&
           MessageBoxW(window,L"Применить выбранные настройки? Текущие сохранятся в файле settings.before-import.ini.",
                       L"Импорт в Stillbar",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
        const auto error=islands::profiles::import_file(file,current);
        if(error!=ERROR_SUCCESS){
            SetWindowTextW(settings_note,error==ERROR_INVALID_DATA?L"В файле нет корректных настроек Stillbar.":
                L"Импорт не удался. Проверьте доступ к файлам.");
            return;
        }
        appearance_pending=false;size_pending=false;
        reload_settings();layout(true);
        SetWindowTextW(settings_note,L"Настройки импортированы.");
    }
    void reveal_control(HWND target){
        const auto found=std::find_if(placements.begin(),placements.end(),[&](const Placement& item){return item.window==target;});if(found==placements.end())return;
        int value=scroll;if(found->y<scroll+10)value=found->y-10;else if(found->y+found->height>scroll+body_height-10)value=found->y+found->height-body_height+10;
        value=std::clamp(value,0,std::max(0,extent-body_height));if(value!=scroll){scroll=value;SetScrollPos(body,SB_VERT,scroll,TRUE);place_content();}
    }
    void paint(HWND target,bool content){
        PAINTSTRUCT paint{};const auto dc=BeginPaint(target,&paint);RECT area{};GetClientRect(target,&area);const auto memory=CreateCompatibleDC(dc);const auto bitmap=CreateCompatibleBitmap(dc,std::max(1L,area.right),std::max(1L,area.bottom));const auto old_bitmap=SelectObject(memory,bitmap);islands::modern::fill(memory,area,palette.background);
        if(content){for(auto rect:cards){rect.left=px(rect.left);rect.right=px(rect.right);rect.top=px(rect.top-scroll);rect.bottom=px(rect.bottom-scroll);islands::modern::rounded(memory,rect,px(8),palette.card,palette.line);}}
        else{const int width=MulDiv(area.right,96,dpi),side=width<820?184:216;RECT bar{0,0,px(side),area.bottom};islands::modern::fill(memory,bar,palette.sidebar);RECT edge{px(side)-1,0,px(side),area.bottom};islands::modern::fill(memory,edge,palette.line);if(icon)DrawIconEx(memory,px(20),px(29),icon,px(28),px(28),0,nullptr,DI_NORMAL);const auto old_font=SelectObject(memory,font);SetBkMode(memory,TRANSPARENT);SetTextColor(memory,palette.text);RECT label{px(58),px(30),px(side-8),px(52)};DrawTextW(memory,L"Stillbar",-1,&label,DT_SINGLELINE|DT_VCENTER);SetTextColor(memory,palette.muted);label={px(22),px(67),px(side-8),px(86)};const auto version=version_text();DrawTextW(memory,version.c_str(),-1,&label,DT_SINGLELINE);SelectObject(memory,old_font);}
        BitBlt(dc,0,0,area.right,area.bottom,memory,0,0,SRCCOPY);SelectObject(memory,old_bitmap);DeleteObject(bitmap);DeleteDC(memory);EndPaint(target,&paint);
    }
