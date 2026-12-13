    using Option=islands::Number islands::Behavior::*;
    struct SettingRow {
        int section;
        HWND label,editor;
        std::wstring title;
        Option field;
        enum Kind { choice,flag,range,action,shortcut,input } kind;
        HWND strength=nullptr;
        Option level=nullptr;
    };
    std::vector<SettingRow> rows;
    HWND demo=nullptr,rule_edit=nullptr,screen_picker=nullptr,preference=nullptr,primary_only=nullptr;
    HWND tray_mode_label=nullptr,tray_mode=nullptr;
    std::array<HWND,8> monitor_controls{};
    std::vector<std::wstring> monitors;
    std::vector<std::wstring> monitor_labels,player_choices;
    std::wstring primary_device;
    bool loading_options=false,edge_ok=false;
    int drag_index=-1;
    static constexpr int demo_id=490;
    static constexpr int magnet_level_id=520,glint_level_id=521;
    static constexpr int tray_mode_id=522,tray_mode_label_id=523;
    static constexpr islands::Number tray_condition=islands::side_clock+1;
    static constexpr int rule_id=491,screen_id=492,primary_id=493,display_first=500;
    enum Action { import_theme=510,export_theme,pin_source,forget_source,sleep_action,lyrics_folder,reset_positions=517 };

    static void option_item(HWND box,const wchar_t* label){
        SendMessageW(box,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
    }
    void add_row(int section,const wchar_t* title,Option field,SettingRow::Kind kind,
                 std::initializer_list<const wchar_t*> choices={},int id=0){
        const int pos=static_cast<int>(rows.size());
        if(!id)id=600+pos;
        HWND editor=nullptr,label=nullptr;
        if(kind==SettingRow::flag || kind==SettingRow::action)
            editor=control(L"BUTTON",title,(kind==SettingRow::flag?BS_AUTOCHECKBOX:BS_OWNERDRAW)|WS_TABSTOP,id);
        else{
            label=control(L"STATIC",title,SS_LEFT,750+pos);
            switch(kind){
            case SettingRow::choice:
                editor=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,id);
                for(auto item:choices)option_item(editor,item);break;
            case SettingRow::range:
                editor=control(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP,id);
                for(const auto& item:islands::fields)if(item.member==field){
                    SendMessageW(editor,TBM_SETRANGE,TRUE,MAKELPARAM(item.low,item.high));
                }
                break;
            case SettingRow::shortcut:
                editor=control(HOTKEY_CLASSW,L"",WS_BORDER|WS_TABSTOP,id);
                SendMessageW(editor,HKM_SETRULES,HKCOMB_NONE|HKCOMB_S,MAKELPARAM(HOTKEYF_CONTROL|HOTKEYF_ALT,0));break;
            case SettingRow::input:
                editor=control(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|WS_BORDER,id);
                SendMessageW(editor,EM_SETLIMITTEXT,511,0);break;
            default:break;
            }
        }
        rows.push_back({section,label,editor,title,field,kind});
    }
    void add_effect(const wchar_t* title,Option flag,Option level,int id){
        add_row(6,title,flag,SettingRow::flag);
        auto& row=rows.back();
        row.level=level;
        row.strength=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,id);
        for(auto label:{L"Минимум",L"Стандарт",L"Максимум"})option_item(row.strength,label);
    }
    void create_options(){
        using B=islands::Behavior;using R=SettingRow;
        demo=control(L"BUTTON",L"Предпросмотр панели. Перетаскивайте островки мышью.",BS_OWNERDRAW|WS_TABSTOP,demo_id);
        SetWindowSubclass(demo,preview_proc,2,reinterpret_cast<DWORD_PTR>(this));
        add_row(5,L"Автоскрытие",&B::hide,R::choice,{L"Выключено",L"Вместе · одна полоска",L"По отдельности",L"Окна до края · все экраны"});
        add_row(5,L"Плеер",&B::player,R::choice,{L"Всегда виден",L"Автоскрытие",L"Виден во время воспроизведения",L"Выезжать слева"});
        add_row(5,L"Приложения",&B::apps,R::choice,{L"Всегда видны",L"Автоскрытие",L"Скрывать при развёрнутом окне"});
        add_row(5,L"Системный трей",&B::tray,R::choice,{L"Всегда виден",L"Автоскрытие",L"Оставить часы",
            L"Выезжать справа",L"Часы справа · трей по нажатию",L"Скрывать при развёрнутом окне"});
        tray_mode_label=control(L"STATIC",L"Режим показа трея",SS_LEFT,tray_mode_label_id);
        tray_mode=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,tray_mode_id);
        for(auto label:{L"Показывать снизу",L"Оставить часы",L"Выезжать справа",L"Часы справа · трей по нажатию"})
            option_item(tray_mode,label);
        add_row(5,L"Движение",&B::motion,R::choice,{L"Опускание",L"Сжатие",L"Растворение"});
        add_row(5,L"Задержка скрытия",&B::delay,R::range);add_row(5,L"Задержка показа",&B::reveal,R::range);
        add_row(5,L"Длительность движения",&B::duration,R::range);
        add_row(5,L"Ширина полоски",&B::length,R::range);add_row(5,L"Высота полоски · 0 скрывает индикатор",&B::thickness,R::range);
        add_row(5,L"Непрозрачность",&B::alpha,R::range);
        add_row(5,L"Цвет полоски",&B::color,R::choice,{L"В тон панели",L"Белый",L"Графит",L"Голубой",L"Сиреневый"});
        add_row(5,L"Прогресс трека на полоске",&B::progress,R::flag);
        add_row(6,L"Тема островков и карточки",&B::theme,R::choice,{L"Настраиваемая",L"Glass · стекло",L"Frosted · матовое стекло",L"Dark · тёмная",L"Clear · прозрачная",L"Цвет обоев",L"По времени · светлая с 7 до 19"});
        add_row(6,L"Глубина тени",&B::shadow,R::range);
        add_effect(L"Увеличивать значок под курсором",&B::magnet,&B::magnet_level,magnet_level_id);
        add_effect(L"Световой блик у курсора",&B::glint,&B::glint_level,glint_level_id);
        add_row(6,L"Объединять соседние островки при тесном расположении",&B::merge,R::flag);
        add_row(6,L"Поочерёдное появление при запуске",&B::intro,R::flag);
        add_row(6,L"Плотный фон поверх развёрнутых окон",&B::adapt,R::flag);
        add_row(6,L"Сбросить расположение островков",nullptr,R::action,{},reset_positions);
        add_row(6,L"Импортировать оформление",nullptr,R::action,{},import_theme);
        add_row(6,L"Экспортировать оформление",nullptr,R::action,{},export_theme);
        add_row(2,L"Стиль",&B::spectrum,R::choice,{L"Волны",L"Столбики",L"Точки"});
        add_row(2,L"Мини-плеер с кнопкой паузы и кольцом прогресса",&B::mini,R::flag);
        add_row(2,L"Раскрывать плеер при смене трека",&B::announce,R::flag);
        add_row(2,L"Системная громкость колёсиком над плеером",&B::wheel,R::flag);
        add_row(2,L"Окрашивать карточку и островок плеера в цвет обложки",&B::tint,R::flag);
        add_row(2,L"Свечение плеера в цвет обложки",&B::widget_effect,R::choice,
                {L"Без эффекта",L"Мягкое свечение",L"Свечение и частицы"});
        add_row(2,L"Синхронный текст из локальных файлов LRC",&B::lyrics,R::flag);
        add_row(2,L"Открыть папку текстов · Исполнитель - Название.lrc",nullptr,R::action,{},lyrics_folder);
        add_row(2,L"Запомнить активное приложение",nullptr,R::action,{},pin_source);preference=rows.back().editor;
        add_row(2,L"Сбросить приоритет источника",nullptr,R::action,{},forget_source);
        add_row(2,L"Таймер сна · до закрытия Stillbar",nullptr,R::choice,{L"Выключен",L"В конце трека",L"Через 15 минут",L"Через 30 минут",L"Через 60 минут"},sleep_action);
        add_row(7,L"Показывать Stillbar только на основном мониторе",nullptr,R::flag,{},primary_id);
        primary_only=rows.back().editor;
        add_row(7,L"Экран для плеера",nullptr,R::choice,{},screen_id);screen_picker=rows.back().editor;
        for(unsigned i=0;i<monitor_controls.size();++i){
            add_row(7,L"Профиль экрана",nullptr,R::choice,{},display_first+i);monitor_controls[i]=rows.back().editor;
        }
        add_row(7,L"Профиль по умолчанию",&B::profile,R::choice);
        for(const auto profile:islands::profile_names)option_item(rows.back().editor,profile);
        add_row(7,L"Уведомления об устройствах, звуке, питании и раскладке",&B::alerts,R::flag);
        add_row(7,L"Сокращать эффекты при работе от батареи",&B::saver,R::flag);
        add_row(7,L"Открыть плеер",&B::player_key,R::shortcut);
        add_row(7,L"Следующий профиль",&B::profile_key,R::shortcut);
        add_row(7,L"Правила приложений · code.exe=2;game.exe=4",nullptr,R::input,{},rule_id);rule_edit=rows.back().editor;
        refresh_monitors();load_options();
    }
    void refresh_monitors(){
        monitors.clear();monitor_labels.clear();primary_device.clear();
        for(const auto w:islands::taskbars()){
            const auto mi=islands::monitor_info(w);if(monitors.size()==monitor_controls.size())break;
            if(!mi.szDevice[0] || std::find(monitors.begin(),monitors.end(),mi.szDevice)!=monitors.end())continue;
            if(mi.dwFlags&MONITORINFOF_PRIMARY)primary_device=mi.szDevice;
            const auto title=islands::monitor_label(mi,GetDpiForWindow(w));
            for(auto& row:rows)if(row.editor==monitor_controls[monitors.size()])SetWindowTextW(row.label,title.c_str());
            monitors.emplace_back(mi.szDevice);monitor_labels.push_back(title);
        }
    }
    void load_monitors(){
        const bool only=settings.behavior.primary_only!=0;
        SendMessageW(primary_only,BM_SETCHECK,only?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(screen_picker,CB_RESETCONTENT,0,0);
        player_choices.clear();player_choices.emplace_back();
        option_item(screen_picker,!only && islands::monitor_profile(settings,primary_device.c_str())==islands::monitor_off?
            L"Основной отключён · выберите экран":L"Основной монитор Windows · автоматически");
        std::size_t player_index=0;
        for(std::size_t i=0;i<monitors.size();++i){
            const auto& device=monitors[i];
            const bool primary=device==primary_device;
            const bool enabled=islands::monitor_enabled(settings,device.c_str(),primary);
            const auto field=monitor_controls[i];
            auto selected=islands::monitor_profile(settings,device.c_str());
            SendMessageW(field,CB_RESETCONTENT,0,0);
            option_item(field,L"Общий профиль");
            for(auto profile:islands::profile_names)option_item(field,profile);
            if(!only || !primary)option_item(field,L"Отключить Stillbar на этом экране");
            if(only && primary && selected==islands::monitor_off)selected=0;
            SendMessageW(field,CB_SETCURSEL,enabled?selected:islands::monitor_off,0);
            EnableWindow(field,!only || primary);
            if(!only && enabled){
                option_item(screen_picker,monitor_labels[i].c_str());
                if(!_wcsicmp(settings.player_device,device.c_str()))player_index=player_choices.size();
                player_choices.push_back(device);
            }
        }
        if(!only && settings.player_device[0] && !player_index){
            const auto label=L"Экран недоступен · сейчас основной ("+std::wstring(settings.player_device)+L")";
            option_item(screen_picker,label.c_str());player_index=player_choices.size();player_choices.emplace_back(settings.player_device);
        }
        SendMessageW(screen_picker,CB_SETCURSEL,player_index,0);
        EnableWindow(screen_picker,!only);
    }
    void row_value(const SettingRow& row){
        using B=islands::Behavior;const auto field=row.field;const auto n=settings.behavior.*field;
        const auto unit=field==&B::delay || field==&B::duration || field==&B::reveal?L" мс":
                        field==&B::length || field==&B::thickness?L" DIP":L"%";
        SetWindowTextW(row.label,(row.title+L"   "+std::to_wstring(n)+unit).c_str());
    }
    void load_options(){
        loading_options=true;
        const auto effective_settings=islands::appearance(settings,nullptr);
        SendMessageW(mode,CB_SETCURSEL,static_cast<WPARAM>(effective_settings.mode),0);
        SendMessageW(minimal_time,BM_SETCHECK,islands::minimal_clock(effective_settings.behavior)?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(dock_toggle,BM_SETCHECK,settings.behavior.dock?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(battery_mode,CB_SETCURSEL,settings.behavior.devices,0);
        SendMessageW(battery_background,BM_SETCHECK,settings.battery_background?BST_CHECKED:BST_UNCHECKED,0);
        const bool conditional=islands::conditional_tray(settings.behavior);
        SendMessageW(tray_mode,CB_SETCURSEL,conditional?settings.behavior.tray-islands::automatic:0,0);
        for(const auto& row:rows)if(row.field){
            const auto value=conditional && row.field==&islands::Behavior::tray?tray_condition:settings.behavior.*row.field;
            if(row.strength){
                SendMessageW(row.strength,CB_SETCURSEL,settings.behavior.*row.level,0);
                EnableWindow(row.strength,value!=0);
            }
            switch(row.kind){
            case SettingRow::choice:SendMessageW(row.editor,CB_SETCURSEL,value,0);break;
            case SettingRow::range:SendMessageW(row.editor,TBM_SETPOS,TRUE,value);row_value(row);break;
            case SettingRow::flag:SendMessageW(row.editor,BM_SETCHECK,value?BST_CHECKED:BST_UNCHECKED,0);break;
            case SettingRow::shortcut:SendMessageW(row.editor,HKM_SETHOTKEY,value,0);break;
            default:break;
            }
        }
        SetWindowTextW(rule_edit,settings.rules);
        SetWindowTextW(preference,settings.preferred[0]?(L"Заменить приоритет · "+std::wstring(settings.preferred)).c_str():L"Запомнить активное приложение");
        load_monitors();
        SendMessageW(GetDlgItem(body,sleep_action),CB_SETCURSEL,sleep_index,0);
        loading_options=false;InvalidateRect(demo,nullptr,FALSE);
    }
    void layout_options(){
        if(page==5 || page==6 || page==7){
            card(0,128);show(demo,20,10,body_width-54,72);show(page_hint,24,88,body_width-62,38);
            SetWindowTextW(page_hint,page==5?(islands::conditional_tray(settings.behavior)?
                L"Пока окно не развёрнуто, трей виден полностью. При разворачивании действует выбранный режим показа.":
                islands::edge_clock(settings.behavior)?
                L"Наведите на правый край внизу экрана, затем нажмите на часы, чтобы раскрыть трей.":
                L"«Вместе» и «По отдельности» включают островки. «Окна до края» изменяет автоскрытие Windows."):
                page==6?(islands::appearance(settings,nullptr).mode==islands::AppearanceMode::islands?L"Наведите на значки или перетащите островки ближе. Нажмите на макет, чтобы повторить эффекты.":L"Эффекты островков появятся при выборе режима «Три плавающих островка»."):
                L"У каждого экрана свой профиль. Выберите «Отключить Stillbar», чтобы оставить на нём панель Windows.");
            extent=142;
        }
        for(const auto& row:rows)if(row.section==page){
            if(row.strength){
                const int w=body_width-62,choice=std::clamp(w/3,130,176);
                const bool narrow=w<420;
                card(extent,narrow?92:54);
                show(row.editor,24,extent+11,narrow?w:w-choice-14,32);
                show(row.strength,narrow?24:24+w-choice,extent+(narrow?48:11),narrow?w:choice,160);
                extent+=narrow?102:64;
                continue;
            }
            if(row.field==&islands::Behavior::spectrum){
                // Keep both controls in one card and next to each other in the tab order.
                const int w=body_width-62,choice=std::clamp(w/3,134,195);
                const bool narrow=w<430;
                const int dy=narrow?38:0;
                card(extent,106+dy);
                show(visualizer,24,extent+14,narrow?w:w-choice-76,30);
                show(row.label,narrow?24:24+w-choice-66,extent+18+dy,60,24);
                show(row.editor,narrow?98:24+w-choice,extent+13+dy,narrow?w-74:choice,160);
                show(visualizer_hint,24,extent+55+dy,w,43);
                EnableWindow(row.label,settings.popup_visualizer!=0);
                EnableWindow(row.editor,settings.popup_visualizer!=0);
                extent+=118+dy;
                continue;
            }
            const int id=GetDlgCtrlID(row.editor);
            if(id>=display_first && id<display_first+8 && static_cast<std::size_t>(id-display_first)>=monitors.size())continue;
            if((row.field==&islands::Behavior::apps || row.field==&islands::Behavior::player || row.field==&islands::Behavior::tray) && settings.behavior.hide!=islands::separate)continue;
            if(page==5 && settings.behavior.hide==islands::edge && (row.kind==SettingRow::range || row.field==&islands::Behavior::motion) &&
                row.field!=&islands::Behavior::length && row.field!=&islands::Behavior::alpha && row.field!=&islands::Behavior::thickness)continue;
            const bool nested=row.field==&islands::Behavior::tray && islands::conditional_tray(settings.behavior);
            const int height=nested?150:row.label?82:54;card(extent,height);
            if(row.label)show(row.label,24,extent+10,body_width-62,22);
            show(row.editor,24,extent+(row.label?36:11),body_width-62,row.kind==SettingRow::choice?220:32);
            if(nested){
                show(tray_mode_label,40,extent+78,body_width-78,22);
                show(tray_mode,40,extent+104,body_width-78,160);
            }
            extent+=height+10;
        }
    }
    bool options_scroll(HWND sender){
        for(const auto& row:rows)if(row.editor==sender && row.kind==SettingRow::range){
            settings.behavior.*row.field=static_cast<unsigned>(SendMessageW(sender,TBM_GETPOS,0,0));row_value(row);return true;
        }
        return false;
    }
    bool options_command(int id,int event){
        if(loading_options)return false;
        if(id==tray_mode_id && event==CBN_SELCHANGE && islands::conditional_tray(settings.behavior)){
            const auto index=SendMessageW(tray_mode,CB_GETCURSEL,0,0);
            if(index<0 || index>islands::side_clock-islands::automatic)return false;
            islands::select_tray(settings.behavior,static_cast<islands::Number>(index)+islands::automatic,true);
            load_options();return true;
        }
        if((id==magnet_level_id || id==glint_level_id) && event==CBN_SELCHANGE){
            for(const auto& row:rows)if(row.strength && GetDlgCtrlID(row.strength)==id){
                const auto level=SendMessageW(row.strength,CB_GETCURSEL,0,0);
                if(!(settings.behavior.*row.field) || level<0 || level>islands::effect_maximum)return false;
                settings.behavior.*row.level=static_cast<islands::Number>(level);
                animate_preview(row.field);return true;
            }
        }
        if(id==rule_id && event==EN_CHANGE){GetWindowTextW(rule_edit,settings.rules,ARRAYSIZE(settings.rules));return true;}
        if(id==primary_id && event==BN_CLICKED){
            settings.behavior.primary_only=SendMessageW(primary_only,BM_GETCHECK,0,0)==BST_CHECKED;
            if(settings.behavior.primary_only)settings.player_device[0]=0;
            load_monitors();return true;
        }
        if(id==screen_id && event==CBN_SELCHANGE){
            const auto index=SendMessageW(screen_picker,CB_GETCURSEL,0,0);
            if(settings.behavior.primary_only || index<0 || static_cast<std::size_t>(index)>=player_choices.size())return false;
            wcsncpy_s(settings.player_device,player_choices[index].c_str(),_TRUNCATE);return true;
        }
        if(id>=display_first && id<display_first+static_cast<int>(monitors.size()) && event==CBN_SELCHANGE){
            const auto i=id-display_first;
            const auto choice=SendMessageW(monitor_controls[i],CB_GETCURSEL,0,0);
            if(choice<0 || choice>islands::monitor_off || !IsWindowEnabled(monitor_controls[i]))return false;
            if(!islands::set_monitor_profile(settings,monitors[i].c_str(),static_cast<unsigned>(choice))){
                load_monitors();SetWindowTextW(page_hint,L"Не удалось сохранить профиль. Все восемь мест для экранов заняты.");return false;
            }
            if(choice==islands::monitor_off && !_wcsicmp(settings.player_device,monitors[i].c_str()))settings.player_device[0]=0;
            load_monitors();return true;
        }
        if(id>=import_theme && id<=reset_positions){
            if(id==sleep_action?event==CBN_SELCHANGE:event==BN_CLICKED)option_action(id);
            return false;
        }
        if(id<600 || id>=600+static_cast<int>(rows.size()))return false;
        const auto& row=rows[id-600];if(!row.field)return false;
        auto& value=settings.behavior.*row.field;
        if(row.kind==SettingRow::choice && event==CBN_SELCHANGE){
            const auto n=static_cast<unsigned>(SendMessageW(row.editor,CB_GETCURSEL,0,0));
            if(row.field==&islands::Behavior::hide && n==islands::edge && !confirm_edge()){
                SendMessageW(row.editor,CB_SETCURSEL,value,0);return false;
            }
            if(row.field==&islands::Behavior::hide){
                islands::select_hide(settings,n);load_options();layout();return true;
            }
            if(row.field==&islands::Behavior::tray){
                if(n>tray_condition)return false;
                const bool conditional=n==tray_condition;
                islands::select_tray(settings.behavior,conditional?value:n,conditional);
                load_options();layout();
                if(conditional)reveal_control(tray_mode,34);
                return true;
            }
            value=n;
            if(row.field==&islands::Behavior::profile){
                load_options();layout();
            }
        }else if(row.kind==SettingRow::flag && event==BN_CLICKED){
            value=SendMessageW(row.editor,BM_GETCHECK,0,0)==BST_CHECKED;
            if(row.strength)EnableWindow(row.strength,value!=0);
            if(row.section==6 && value)animate_preview(row.field);
        }
        else if(row.kind==SettingRow::shortcut && event==EN_CHANGE){
            value=static_cast<unsigned>(SendMessageW(row.editor,HKM_GETHOTKEY,0,0));apply_shortcuts();
        }else return false;
        return true;
    }
