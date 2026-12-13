#pragma once
#include <windows.h>
#include <initializer_list>

namespace islands {
// Keep the user's intent across an early logon and an Explorer restart.
// Poll only while the shell is missing. TaskbarCreated still works after the timeout.
class TaskbarStartup {
    bool requested_=false;
    ULONGLONG next_=0,deadline_=0;
public:
    enum class Action { none, connect, timeout };
    bool wanted()const{return requested_;}
    bool waiting()const{return next_!=0;}
    bool due(ULONGLONG now)const{return waiting() && now>=next_;}
    void cancel(){*this={};}
    void wait(ULONGLONG now){
        requested_=true;
        if(!waiting()){next_=now+500;deadline_=now+60000;}
    }
    void started(HRESULT result,ULONGLONG now){
        if(result==HRESULT_FROM_WIN32(ERROR_NOT_FOUND)){wait(now);return;}
        cancel();
        requested_=SUCCEEDED(result);
    }
    Action observe(ULONGLONG now,DWORD pid,DWORD connected_pid){
        if(!requested_)return Action::none;
        if(pid){
            next_=deadline_=0;
            return pid==connected_pid?Action::none:Action::connect;
        }
        if(!due(now))return Action::none;
        if(now>=deadline_){next_=deadline_=0;return Action::timeout;}
        next_=now+1000;
        return Action::none;
    }
};

// Shell_TrayWnd can precede the diagnostics endpoint. Only retry if no
// endpoint was found, never after the provider connected or rejected us.
template<class Attach,class Wait>
HRESULT attach_when_ready(Attach attach,Wait wait) {
    auto result=attach();
    for(DWORD delay:{250u,500u,1000u,2000u,3000u}){
        if(result!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND) || !wait(delay))break;
        result=attach();
    }
    return result;
}
}
