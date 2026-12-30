#pragma once
// 由 gui.cpp 在 ui 命名空间内包含。密码使用原有可擦除缓冲区。
struct Prompt {
    wstring title,value;
    std::shared_ptr<PasswordData> current,next;
    bool password=false;
    static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<Prompt*>(GetWindowLongPtrW(h,DWLP_USER));
        if (msg==WM_INITDIALOG) {
            modal_style(h,msg,wp,lp);
            self=reinterpret_cast<Prompt*>(lp);
            SetWindowLongPtrW(h,DWLP_USER,lp);
            for (int id=11;id<=13;++id)
                SendDlgItemMessageW(h,id,EM_SETLIMITTEXT,self->password?4095:1014,0);
            if (!self->password) {
                SetWindowTextW(h,self->title.c_str());
                bool move=self->title.find(L"重命名")==0;
                bool directory=self->title.find(L"输入目录")==0;
                SetDlgItemTextW(h,20,move?L"文件名与相对目录":directory?L"目录路径":L"新保险箱名称");
                SetDlgItemTextW(h,23,move?L"用 / 分隔多层目录。仅填写文件名会移至根目录。":
                    directory?L"导入文件后，目录会随文件一起保存。":L"请选择一个尚未使用的名称，已有文件夹不会被覆盖。");
                SetDlgItemTextW(h,11,self->value.c_str());
            }
            return TRUE;
        }
        if (msg!=WM_COMMAND || !self) return modal_style(h,msg,wp,lp);
        if(HIWORD(wp)==EN_SETFOCUS || HIWORD(wp)==EN_KILLFOCUS) InvalidateRect(h,nullptr,TRUE);
        if (LOWORD(wp)==IDCANCEL) { EndDialog(h,IDCANCEL); return TRUE; }
        if (LOWORD(wp)!=IDOK) return FALSE;
        try {
            if (self->password) {
                auto a=std::make_shared<PasswordData>(GetDlgItem(h,11));
                auto b=std::make_shared<PasswordData>(GetDlgItem(h,12));
                PasswordData repeat(GetDlgItem(h,13));
                require(b->view()==repeat.view(),Errc::invalid_input,"两次新密码不一致");
                self->current=a;
                self->next=b;
            } else {
                self->value=read_text(GetDlgItem(h,11));
                require(!self->value.empty(),Errc::invalid_input,"请输入名称");
            }
            EndDialog(h,IDOK);
        } catch(...) {
            if (self->password) for (int i=11;i<=13;++i) SetDlgItemTextW(h,i,L"");
            Notice{L"请检查输入",L"还需要确认以下内容",self->password?
                L"请完整填写，确保两次新密码一致。":L"请输入有效名称。",false}.show(h);
            SetFocus(GetDlgItem(h,11));
        }
        return TRUE;
    }
    bool ask(HWND owner,bool secret=false) {
        password=secret;
        return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(secret?3:2),
                               owner,dialog,LPARAM(this))==IDOK;
    }
};
inline wstring readable(uint64_t bytes) {
    if (bytes<1024) return number(bytes)+L" B";
    double value=double(bytes);
    int unit=0;
    const wchar_t* units[]={L"B",L"KiB",L"MiB",L"GiB",L"TiB",L"PiB",L"EiB"};
    while(value>=1024 && unit<6) {value/=1024;++unit;}
    wchar_t s[64];
    swprintf_s(s,L"%.1f %s",value,units[unit]);
    return s;
}
inline int category_of(const wstring& name) {
    auto ext=fs::path(name).extension().wstring();
    if(ext.size()<2) return 5;
    CharLowerBuffW(ext.data(),DWORD(ext.size()));
    for (auto s:{L".png",L".jpg",L".jpeg",L".webp",L".bmp",L".gif",L".svg"}) if(ext==s) return 1;
    for (auto s:{L".txt",L".pdf",L".doc",L".docx",L".xls",L".xlsx",L".pptx",L".md",L".csv"}) if(ext==s) return 2;
    for (auto s:{L".mp4",L".mov",L".mkv",L".avi",L".mp3",L".wav",L".flac"}) if(ext==s) return 3;
    for (auto s:{L".zip",L".rar",L".7z",L".gz",L".tar"}) if(ext==s) return 4;
    return 5;
}
inline LPCWSTR prefKey=nullptr;
inline DWORD preference(LPCWSTR name,DWORD fallback) {
    DWORD value=0,n=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,prefKey,name,RRF_RT_REG_DWORD,nullptr,&value,&n)==ERROR_SUCCESS?value:fallback;
}
inline void save_pref(LPCWSTR name,DWORD value) {
    HKEY key=nullptr;
    auto rc=RegCreateKeyExW(HKEY_CURRENT_USER,prefKey,0,nullptr,REG_OPTION_NON_VOLATILE,
                            KEY_SET_VALUE,nullptr,&key,nullptr);
    if (rc==ERROR_SUCCESS) {
        rc=RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<const BYTE*>(&value),sizeof(value));
        RegCloseKey(key);
    }
    require(rc==ERROR_SUCCESS,Errc::io,"无法保存偏好设置，Windows 错误 "+std::to_string(rc));
}
inline void palette(bool dark) {
    white=dark?0x1B2C42:0xFFFFFF;
    surface=dark?0x142337:0xF3F6FA;
    subtle=dark?0x194548:0xE4F6F2;
    danger=dark?0xFF9D9D:0xBF3846;
    paper=dark?0x20334A:0xF3F7FB;
    ink=dark?0xEEF6FF:0x142B48;
    muted=dark?0xB3C7DD:0x5B6F83;
    line=dark?0x385169:0xDDE5ED;
    teal=dark?0x5BDFCA:0x007B73;
}
