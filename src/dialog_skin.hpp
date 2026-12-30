#pragma once
// 对话框按可用工作区单独限幅。测试可以传入不同工作区，不改变桌面配置。
inline double modal_scale(HWND h) {
    auto n=INT_PTR(GetPropW(h,L"svScale"));
    return n?n/10000.0:GetDpiForWindow(h)/96.0;
}
inline void size_modal(HWND h,Display target) {
    double native=GetDpiForWindow(h)/96.0;
    RECT client{};
    GetClientRect(h,&client);
    DWORD style=DWORD(GetWindowLongPtrW(h,GWL_STYLE)),ex=DWORD(GetWindowLongPtrW(h,GWL_EXSTYLE));
    auto size=fit(target,client.right/native,client.bottom/native,style,ex);
    auto ratio=size.scale/native;
    SetPropW(h,L"svScale",HANDLE(INT_PTR(std::lround(size.scale*10000))));
    if (std::abs(ratio-1)<0.0001) return;
    auto face=font(14,size.scale);
    SetPropW(h,L"svFont",face);
    for(auto child=GetWindow(h,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        RECT box{};
        GetWindowRect(child,&box);
        MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&box),2);
        int x=px(box.left,ratio),y=px(box.top,ratio);
        SendMessageW(child,WM_SETFONT,WPARAM(face),FALSE);
        MoveWindow(child,x,y,px(box.right,ratio)-x,px(box.bottom,ratio)-y,FALSE);
    }
    auto pos=centered(target,size);
    RECT outer{0,0,px(client.right,ratio),px(client.bottom,ratio)};
    AdjustWindowRectExForDpi(&outer,style,FALSE,ex,GetDpiForWindow(h));
    SetWindowPos(h,nullptr,pos.x,pos.y,outer.right-outer.left,outer.bottom-outer.top,
                 SWP_NOZORDER|SWP_NOACTIVATE);
}
// 对话框沿用系统焦点、快捷键和密码编辑控件，所有颜色来自主窗口主题。
inline INT_PTR modal_style(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_INITDIALOG) {
        BOOL night=surface==0x142337;
        DwmSetWindowAttribute(h,20,&night,sizeof(night));
        SetPropW(h,L"svPage",CreateSolidBrush(rgb(surface)));
        SetPropW(h,L"svField",CreateSolidBrush(rgb(white)));
        if(!GetPropW(h,L"svScale"))
            size_modal(h,display_at(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),GetDpiForWindow(h)));
        auto dpi=modal_scale(h);
        for(int i=11;i<=13;++i) {
            auto edit=GetDlgItem(h,i);
            if(!edit) continue;
            RECT r{};
            GetWindowRect(edit,&r);
            MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&r),2);
            int pad=px(12,dpi),height=px(23,dpi);
            SetWindowLongPtrW(edit,GWL_EXSTYLE,GetWindowLongPtrW(edit,GWL_EXSTYLE)&~WS_EX_CLIENTEDGE);
            SetWindowLongPtrW(edit,GWL_STYLE,GetWindowLongPtrW(edit,GWL_STYLE)&~WS_BORDER);
            SetWindowPos(edit,nullptr,r.left+pad,(r.top+r.bottom-height)/2,r.right-r.left-2*pad,
                         height,SWP_FRAMECHANGED|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        return FALSE;
    }
    if((msg==WM_PAINT || msg==WM_PRINTCLIENT) && GetDlgItem(h,11)) {
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):HDC(wp);
        if(msg==WM_PRINTCLIENT) GetClientRect(h,&ps.rcPaint);
        FillRect(dc,&ps.rcPaint,HBRUSH(GetPropW(h,L"svPage")));
        double dpi=modal_scale(h);
        Canvas c{dc,dpi};
        for(int i=11;i<=13;++i) {
            auto edit=GetDlgItem(h,i);
            if(!edit) continue;
            RECT r{};
            GetWindowRect(edit,&r);
            MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&r),2);
            c.box(int(r.left/dpi)-12,int(r.top/dpi)-9,int((r.right-r.left)/dpi)+24,41,8,white,
                  GetFocus()==edit?teal:line);
        }
        if(msg==WM_PAINT) EndPaint(h,&ps);
        return TRUE;
    }
    if(msg==WM_DESTROY) {
        RemovePropW(h,L"svScale");
        DeleteObject(RemovePropW(h,L"svFont"));
        DeleteObject(RemovePropW(h,L"svPage"));
        DeleteObject(RemovePropW(h,L"svField"));
    }
    if(msg==WM_CTLCOLORDLG)return INT_PTR(GetPropW(h,L"svPage"));
    if(msg==WM_CTLCOLOREDIT || msg==WM_CTLCOLORSTATIC) {
        int id=GetDlgCtrlID(HWND(lp));
        bool field=msg==WM_CTLCOLOREDIT || id==30;
        SetBkColor(HDC(wp),rgb(field?white:surface));
        SetTextColor(HDC(wp),rgb(id==23?muted:id==20 && GetDlgItem(h,IDYES)?danger:ink));
        return INT_PTR(GetPropW(h,field?L"svField":L"svPage"));
    }
    if(msg!=WM_DRAWITEM) return FALSE;
    const auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
    const auto s=modal_scale(h);
    Canvas c{d.hDC,s};
    int w=int(std::lround(d.rcItem.right/s)),height=int(std::lround(d.rcItem.bottom/s));
    bool ok=d.CtlID==IDOK,remove=d.CtlID==IDYES,down=d.itemState&ODS_SELECTED;
    FillRect(d.hDC,&d.rcItem,HBRUSH(GetPropW(h,L"svPage")));
    DWORD fill=remove?(down?0x9E2437:0xC43D4C):ok?(down?0x00665F:0x007B72):down?subtle:white;
    c.box(0,0,w,height,8,fill,d.itemState&ODS_FOCUS?teal:ok||remove?0:line);
    c.text(read_text(d.hwndItem),0,0,w,height,14,ok||remove?0xFFFFFF:ink,true,DT_CENTER);
    if(d.itemState&ODS_FOCUS) {
        RECT r=d.rcItem;
        InflateRect(&r,-5,-5);
        DrawFocusRect(d.hDC,&r);
    }
    return TRUE;
}

struct Notice {
    LPCWSTR title,heading;
    wstring body;
    bool destructive;
    static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        if (msg==WM_INITDIALOG) {
            auto info=reinterpret_cast<Notice*>(lp);
            modal_style(h,msg,wp,lp);
            SetWindowTextW(h,info->title);
            SetDlgItemTextW(h,20,info->heading);
            auto body=GetDlgItem(h,30);
            SetWindowLongPtrW(body,GWL_EXSTYLE,GetWindowLongPtrW(body,GWL_EXSTYLE)&~WS_EX_CLIENTEDGE);
            SetWindowLongPtrW(body,GWL_STYLE,GetWindowLongPtrW(body,GWL_STYLE)&~WS_BORDER);
            SetWindowPos(body,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
            SetWindowTextW(body,info->body.c_str());
            RECT r{};
            GetClientRect(body,&r);
            int pad=px(12,modal_scale(h));
            InflateRect(&r,-pad,-pad);
            SendMessageW(body,EM_SETRECT,0,LPARAM(&r));
            TEXTMETRICW tm{};
            auto dc=GetDC(body);
            auto old=SelectObject(dc,HFONT(SendMessageW(body,WM_GETFONT,0,0)));
            GetTextMetricsW(dc,&tm);
            SelectObject(dc,old);
            ReleaseDC(body,dc);
            if(SendMessageW(body,EM_GETLINECOUNT,0,0)*tm.tmHeight<=r.bottom-r.top)
                ShowScrollBar(body,SB_VERT,FALSE);
            auto safe=info->destructive?IDNO:IDOK;
            SendMessageW(h,DM_SETDEFID,safe,0);
            SetFocus(GetDlgItem(h,safe));
            return FALSE;
        }
        if (msg==WM_CLOSE) {EndDialog(h,IDCANCEL);return TRUE;}
        if (msg==WM_COMMAND && (LOWORD(wp)==IDYES || LOWORD(wp)==IDNO ||
            LOWORD(wp)==IDCANCEL || LOWORD(wp)==IDOK)) {
            EndDialog(h,LOWORD(wp));return TRUE;
        }
        return modal_style(h,msg,wp,lp);
    }
    bool show(HWND owner) {
        for (size_t pos=0;(pos=body.find(L'\n',pos))!=body.npos;pos+=2)
            body.insert(pos,1,L'\r');
        return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(destructive?4:5),
                               owner,proc,LPARAM(this))==IDYES;
    }
};
