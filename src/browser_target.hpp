#pragma once
#include <algorithm>
#include <cwctype>
#include <string_view>

namespace islands::browser {
// The host is staged with a distinct filename for each native messaging
// registration. Events, focus requests and opt-out belong to one browser.
struct Target {
    const wchar_t *label,*extensions_url,*registry,*host,*app_id,*window_class;
    const wchar_t *connected,*disable,*open,*opened,*failed;
    bool chrome;
};
inline constexpr Target yandex{
    L"Яндекс Браузер",L"browser://extensions",L"Software\\Chromium\\NativeMessagingHosts\\org.stillbar.media",
    L"Stillbar.BrowserHost.exe",L"Stillbar.Yandex.Media",L"Stillbar.BrowserHost",
    L"Local\\Stillbar.Yandex.Connected.v1",L"Local\\Stillbar.Yandex.Disable.v1",
    L"Local\\Stillbar.Yandex.OpenExtensions.v1",L"Local\\Stillbar.Yandex.ExtensionsOpened.v1",
    L"Local\\Stillbar.Yandex.ExtensionsFailed.v1",false
};
inline constexpr Target chrome{
    L"Google Chrome",L"chrome://extensions",L"Software\\Google\\Chrome\\NativeMessagingHosts\\org.stillbar.media",
    L"Stillbar.ChromeHost.exe",L"Stillbar.Chrome.Media",L"Stillbar.ChromeHost",
    L"Local\\Stillbar.Chrome.Connected.v1",L"Local\\Stillbar.Chrome.Disable.v1",
    L"Local\\Stillbar.Chrome.OpenExtensions.v1",L"Local\\Stillbar.Chrome.ExtensionsOpened.v1",
    L"Local\\Stillbar.Chrome.ExtensionsFailed.v1",true
};
}

namespace islands {
inline std::wstring_view application_name(std::wstring_view id) {
    const auto slash=id.find_last_of(L"/\\");
    return slash==id.npos?id:id.substr(slash+1);
}
inline bool application_is(std::wstring_view name,std::wstring_view expected) {
    return name.size()==expected.size() && std::equal(name.begin(),name.end(),expected.begin(),
        [](wchar_t a,wchar_t b){return std::towlower(a)==std::towlower(b);});
}
inline bool chrome_session(std::wstring_view id) {
    const auto name=application_name(id);
    // Chrome supplies an executable path or a profile-specific app ID.
    return application_is(name.substr(0,name.find(L'.')),L"chrome") ||
           application_is(name,L"Google.Chrome") || application_is(name,L"chromium.exe");
}
inline bool cent_browser_session(std::wstring_view id) {
    const auto name=application_name(id);
    return application_is(name.substr(0,name.find(L'.')),L"CentBrowser");
}
// Window IDs can distinguish profiles even when every window belongs to one
// browser process. The track title only breaks ties within an identity tier.
enum class SourceMatch { none, executable, process, window };
inline SourceMatch source_match(std::wstring_view app,std::wstring_view window_id,std::wstring_view process_id,
                                std::wstring_view executable) {
    if(app.empty())return SourceMatch::none;
    if(application_is(app,window_id))return SourceMatch::window;
    const auto name=application_name(app);
    const bool cent=cent_browser_session(app);
    const bool chrome_profile=application_is(name.substr(0,7),L"Chrome.") && !application_is(name,L"chrome.exe");
    if(!window_id.empty() && (cent || chrome_profile))return SourceMatch::none;
    if(application_is(app,process_id))return SourceMatch::process;
    if(executable.empty() || cent)return SourceMatch::none;
    if(application_is(name,executable) || (chrome_session(app) && application_is(executable,L"chrome.exe")))
        return SourceMatch::executable;
    return SourceMatch::none;
}
inline const browser::Target* browser_bridge(std::wstring_view id) {
    const auto name=application_name(id);
    for(const auto target:{&browser::yandex,&browser::chrome})
        if(application_is(name,target->app_id) || application_is(name,target->host))return target;
    return nullptr;
}
}
