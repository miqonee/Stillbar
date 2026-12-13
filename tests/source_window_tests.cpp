#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "source_window.hpp"
#include <cassert>
#include <iostream>
#include <string>

using namespace islands;

// Supply real window IDs without changing the active application or requiring
// an installed browser. All candidates deliberately share one executable.
static HWND candidate(const std::wstring& profile,const wchar_t* caption,HWND owner=nullptr){
    const auto w=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",caption,WS_POPUP,
                                 -32000,-32000,1,1,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(w);
    Microsoft::WRL::ComPtr<IPropertyStore> store;
    assert(SUCCEEDED(SHGetPropertyStoreForWindow(w,IID_PPV_ARGS(&store))));
    constexpr PROPERTYKEY key=INIT_PKEY_AppUserModel_ID;
    PROPVARIANT id{};
    id.vt=VT_LPWSTR;id.pwszVal=const_cast<wchar_t*>(profile.c_str());
    assert(SUCCEEDED(store->SetValue(key,id)));
    ShowWindow(w,SW_SHOWNOACTIVATE);
    return w;
}

int main(){
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    const auto app=L"CentBrowser.StillbarTest."+std::to_wstring(GetCurrentProcessId());
    const auto music=candidate(app,L"Вечерняя музыка — Cent Browser");
    const auto other=candidate(app,L"Mail");
    const auto foreign=candidate(app+L".Other",L"Вечерняя музыка");
    const auto popup=candidate(app,L"Вечерняя музыка",other);
    assert(find_source_window(app,L"вечерняя МУЗЫКА")==music);
    assert(find_source_window(app,L"Mail")==other);
    assert(find_source_window(app+L".Other",L"Mail")==foreign);
    assert(!find_source_window(app+L".Missing",L"Mail"));
    assert(!find_source_window(L"Stillbar.Chrome.Media",L"Mail"));
    ShowWindow(music,SW_HIDE);
    assert(find_source_window(app,L"Вечерняя музыка")==other);
    assert(find_source_window(app,L"")==other);
    for(auto w:{popup,foreign,other,music})DestroyWindow(w);
    assert(!find_source_window(app,L"Mail"));
    CoUninitialize();
    std::cout<<"PASS: source window identity, caption, ownership and visibility\n";
}
