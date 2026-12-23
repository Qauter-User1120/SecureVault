#include "internal.hpp"
#include "gui.hpp"
#include "painting.hpp"
#include "file_dialog.hpp"
#include <commctrl.h>
#include <thread>
#include <functional>
#include <utility>

namespace ui {
using namespace sv;
using namespace sv::detail;
constexpr int W=920,H=600;
constexpr UINT Done=WM_APP+1;
wstring wide(const std::string& s) { return fs::u8path(s).wstring(); }
wstring number(uint64_t n) {
    auto s=std::to_wstring(n);
    for (int i=int(s.size())-3;i>0;i-=3) s.insert(i,L",");
    return s;
}
wstring read_text(HWND control) {
    wstring s(GetWindowTextLengthW(control)+1,L'\0');
    s.resize(GetWindowTextW(control,s.data(),int(s.size())));
    return s;
}
// 密码不进入普通字符串、窗口标题或日志。读取后立即清空编辑框及撤销记录。
struct PasswordData {
    Secret<std::array<char,16384>> data;
    int length=0;
    explicit PasswordData(HWND control) {
        Secret<std::array<wchar_t,4096>> buffer;
        int n=GetWindowTextW(control,buffer.value.data(),4096);
        SetWindowTextW(control,L"");
        SendMessageW(control,EM_EMPTYUNDOBUFFER,0,0);
        length=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,buffer.value.data(),n,
                                   data.value.data(),16384,nullptr,nullptr);
        require(length>0,Errc::invalid_input,"请输入有效的主密码");
    }
    std::string_view view() const { return {data.value.data(),size_t(length)}; }
};

class Window {
    HWND win{};
    double scale;
    HFONT normal;
    HBRUSH background=CreateSolidBrush(rgb(white));
    Vault vault;
    bool creating=false, unlocked=false, busy=false, failed=false;
    fs::path folder,root;
    std::vector<Entry> entries;
    std::vector<size_t> visible;
    std::thread worker;
    // 后台线程只写结果，界面线程 join 后才读取。
    std::vector<Entry> result;
    wstring error,success;
    bool reload=false;

    int p(int n) const {return px(n,scale);}
    HWND ctl(int id) const {return GetDlgItem(win,id);}
    void place(int id,int x,int y,int w,int h) {
        MoveWindow(ctl(id),p(x),p(y),p(w),p(h),TRUE);
    }
    void add(int id,LPCWSTR cls,LPCWSTR label,DWORD style) {
        HWND control=CreateWindowExW(0,cls,label,WS_CHILD|style,0,0,1,1,win,
                       reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        if(!control) throw Error(Errc::io,"无法创建界面控件");
        SendMessageW(control,WM_SETFONT,WPARAM(normal),TRUE);
    }
    void button(int id,LPCWSTR label,int x,int y,int w,int h) {
        add(id,L"BUTTON",label,WS_TABSTOP|BS_OWNERDRAW);
        SetWindowSubclass(ctl(id),button_proc,1,0);
        place(id,x,y,w,h);
    }
    static LRESULT CALLBACK button_proc(HWND b,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
        if (msg==WM_MOUSEMOVE && !GetPropW(b,L"hover")) {
            TRACKMOUSEEVENT event{sizeof(event),TME_LEAVE,b,0};
            if (TrackMouseEvent(&event)) SetPropW(b,L"hover",HANDLE(1));
            InvalidateRect(b,nullptr,FALSE);
        } else if (msg==WM_MOUSELEAVE || msg==WM_NCDESTROY) {
            RemovePropW(b,L"hover");
            if (msg==WM_MOUSELEAVE) InvalidateRect(b,nullptr,FALSE);
        } else if (msg==WM_SETCURSOR && IsWindowEnabled(b)) {
            SetCursor(LoadCursorW(nullptr,IDC_HAND));
            return TRUE;
        }
        return DefSubclassProc(b,msg,wp,lp);
    }
    void edit(int id,LPCWSTR cue,bool secret=false) {
        add(id,L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|(secret?ES_PASSWORD:0));
        SendMessageW(ctl(id),EM_SETLIMITTEXT,secret?4095:255,0);
        SendMessageW(ctl(id),EM_SETCUEBANNER,FALSE,LPARAM(cue));
    }
    void setup() {
        button(OpenTab,L"打开保险箱",418,40,216,40);
        button(NewTab,L"新建保险箱",636,40,216,40);
        button(Browse,L"选择文件夹",737,0,115,42);
        edit(Name,L"例如：我的资料");
        edit(Password,L"输入主密码",true);
        edit(Repeat,L"再次输入主密码",true);
        button(Submit,L"解锁保险箱",418,0,434,48);
        edit(Search,L"搜索文件名");
        place(Search,103,183,229,24);
        button(Import,L"导入文件",728,107,148,45);
        button(Export,L"导出",544,174,104,40);
        button(Remove,L"删除",658,174,104,40);
        button(Refresh,L"刷新",772,174,104,40);
        button(Lock,L"锁定",762,20,114,42);
        add(Files,L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT);
        place(Files,45,278,830,252);
        SendMessageW(ctl(Files),LB_SETITEMHEIGHT,0,p(50));
        add(Status,L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS);
        layout();
    }
    void status(const wstring& message,bool bad=false) {
        failed=bad;
        SetWindowTextW(ctl(Status),message.c_str());
        InvalidateRect(ctl(Status),nullptr,TRUE);
    }
    void clear_inputs() {
        for(int id : {Name,Password,Repeat,Search}) {
            SetWindowTextW(ctl(id),L"");
            SendMessageW(ctl(id),EM_EMPTYUNDOBUFFER,0,0);
        }
    }
    void layout() {
        for(int i=OpenTab;i<=Status;++i) {
            bool shown=i==Status || (unlocked ? i>=Import : i<=Submit && (creating || (i!=Name && i!=Repeat)));
            ShowWindow(ctl(i),shown?SW_SHOW:SW_HIDE);
        }
        place(Browse,737,creating?139:222,115,42);
        place(Name,432,234,405,24);
        place(Password,432,creating?319:326,405,24);
        place(Repeat,432,404,405,24);
        place(Submit,418,creating?463:395,434,48);
        place(Status,unlocked?46:418,unlocked?550:528,unlocked?830:434,42);
        SetWindowTextW(ctl(Submit),creating?L"创建并解锁":L"解锁保险箱");
        InvalidateRect(win,nullptr,TRUE);
        for(int i=OpenTab;i<=Status;++i) InvalidateRect(ctl(i),nullptr,TRUE);
        SetFocus(ctl(unlocked?Search:Browse));
    }
    void field(Canvas c,LPCWSTR label,int y,int width,int id) {
        c.text(label,418,y-30,430,25,14,ink,true);
        c.box(418,y,width,43,9,white,GetFocus()==ctl(id)?teal:line);
    }
    void paint(Canvas c) {
        c.box(0,0,W,H,0,white);
        if (!unlocked) {
            c.artwork();
            c.box(414,36,442,48,12,paper);
            if (!creating) {
                c.text(L"欢迎回来",418,112,430,46,30,ink,true);
                c.text(L"选择已有保险箱，输入主密码即可解锁。",418,158,434,26,15,muted);
            }
            int y=creating?139:222;
            field(c,creating?L"存放位置":L"保险箱文件夹",y,309,Browse);
            c.folder(431,y+14,19);
            c.text(folder.empty()?L"尚未选择":folder.wstring(),460,y,252,43,14,
                   folder.empty()?muted:ink,false,DT_PATH_ELLIPSIS);
            if (creating) {
                field(c,L"保险箱名称",224,434,Name);
                field(c,L"确认主密码",394,434,Repeat);
            }
            field(c,L"主密码",creating?309:316,434,Password);
            c.text(creating?L"请妥善保管主密码，遗忘后无法恢复。":L"首次使用？点击上方「新建保险箱」。",
                   418,creating?568:458,434,25,13,muted,false,DT_CENTER);
        } else {
            c.box(0,0,W,82,0,navy);
            c.brand();
            c.box(650,26,93,30,14,0x184452);
            c.text(L"●  已解锁",650,26,93,30,13,mint,true,DT_CENTER);
            c.text(root.filename().wstring(),44,94,650,44,26,ink,true);
            c.text(root.wstring(),45,135,650,24,13,muted,false,DT_PATH_ELLIPSIS);
            c.box(44,173,309,42,9,white,GetFocus()==ctl(Search)?teal:line);
            c.icon(L"\uE721",61,183,17,muted);
            c.text(L"共 "+number(entries.size())+L" 个文件",365,174,165,40,14,muted);
            c.box(44,235,832,299,12,white,line);
            c.box(45,236,830,41,9,paper);
            c.text(L"文件名称",68,237,360,40,14,muted,true);
            c.text(L"原始大小（字节）",610,237,213,40,14,muted,true,DT_RIGHT);
            if (visible.empty()) {
                c.folder(426,339,68);
                c.text(entries.empty()?L"保险箱里还没有文件":L"没有找到匹配的文件",54,406,812,32,19,ink,true,DT_CENTER);
                c.text(entries.empty()?L"点击右上角「导入文件」添加第一份文件。":L"请更换搜索词。",
                       54,445,812,28,14,muted,false,DT_CENTER);
            }
        }
    }
    void draw(DRAWITEMSTRUCT& d) {
        Canvas c{d.hDC,scale};
        int w=int(std::lround((d.rcItem.right-d.rcItem.left)/scale));
        int h=int(std::lround((d.rcItem.bottom-d.rcItem.top)/scale));
        int id=d.CtlID;
        if (id==Files) {
            if (d.itemID>=visible.size()) return;
            const auto& e=entries[visible[d.itemID]];
            int y=int(std::lround(d.rcItem.top/scale));
            bool selected=d.itemState&ODS_SELECTED;
            c.box(0,y,w,h,0,selected?0xDDF7F3:white);
            c.icon(L"\uE8A5",20,y+13,19,teal);
            c.text(wide(e.name_utf8),57,y,515,h,15,ink,selected);
            c.text(number(e.size),580,y,198,h,15,muted,false,DT_RIGHT);
            c.box(18,y+h-1,w-36,1,0,paper);
            return;
        }
        bool tab=id==OpenTab || id==NewTab;
        bool active=tab && (creating==(id==NewTab));
        bool primary=id==Submit || id==Import;
        bool disabled=d.itemState&ODS_DISABLED;
        bool down=d.itemState&ODS_SELECTED;
        DWORD bg=primary?teal:id==Lock?0x223C5C:tab&&!active?paper:white;
        DWORD fg=primary||id==Lock?white:id==Remove?0xB43845:tab&&!active?muted:teal;
        DWORD border=primary||id==Lock||tab?0:line;
        if (GetPropW(d.hwndItem,L"hover"))
            bg=primary?0x006C65:id==Lock?0x324F71:id==Remove?0xFFF1F2:0xE6F7F5;
        if(down) bg=primary?0x005F5B:id==Lock?0x304863:0xDAF4F1;
        if(disabled) {bg=paper;fg=0x8999A9;}
        if (d.itemState&ODS_FOCUS) border=primary||id==Lock?mint:teal;
        c.box(0,0,w,h,0,id==Lock?navy:tab?paper:white);
        c.box(0,0,w,h,9,bg,border);
        auto label=read_text(d.hwndItem);
        const wchar_t* glyph=id==Import?L"\uE710":id==Export?L"\uE896":id==Remove?L"\uE74D":
            id==Refresh?L"\uE72C":id==Lock?L"\uE72E":nullptr;
        if(glyph) c.icon(glyph,(w-int(label.size())*15-28)/2,(h-20)/2,16,fg);
        c.text(label,glyph?24:0,0,w-(glyph?24:0),h,primary?16:15,fg,true,DT_CENTER);
    }
    int selection() const {
        int row=int(SendMessageW(ctl(Files),LB_GETCURSEL,0,0));
        return row>=0 && size_t(row)<visible.size()?int(visible[row]):-1;
    }
    void controls() {
        for(int i=OpenTab;i<Status;++i) {
            bool enabled=!busy && ((i!=Export && i!=Remove) || selection()>=0);
            EnableWindow(ctl(i),enabled);
        }
    }
    void filter() {
        HWND list=ctl(Files);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        visible.clear();
        auto query=read_text(ctl(Search));
        for (size_t i=0;i<entries.size();++i) {
            auto s=wide(entries[i].name_utf8);
            if (!query.empty() && FindNLSStringEx(LOCALE_NAME_INVARIANT,FIND_FROMSTART|NORM_IGNORECASE,
                s.c_str(),-1,query.c_str(),-1,nullptr,nullptr,nullptr,0)<0) continue;
            visible.push_back(i);
            SendMessageW(list,LB_ADDSTRING,0,LPARAM(i));
        }
        ShowWindow(list,unlocked && !visible.empty()?SW_SHOW:SW_HIDE);
        controls();
        InvalidateRect(win,nullptr,TRUE);
    }
    void lock() {
        vault.lock();
        entries.clear();
        result.clear();
        root.clear();
        folder.clear();
        success.clear();
        error.clear();
        unlocked=creating=false;
        clear_inputs();
        filter();
        layout();
        status(L"已锁定，请重新选择保险箱。");
    }
    // 每次只执行一个任务。工作线程不访问界面控件，防止锁定或关闭与文件写入并发。
    void start(const wstring& progress,const wstring& completed,bool refresh,std::function<void()> action) {
        error.clear();
        result.clear();
        success=completed;
        reload=refresh;
        status(progress);
        worker=std::thread([this,task=std::move(action)]() mutable {
            try {
                task();
                task=nullptr; // 解锁后立即释放密码缓冲区，再扫描对象。
                if (reload) {
                    result=vault.list();
                    std::sort(result.begin(),result.end(),[](const Entry& a,const Entry& b){
                        return a.name_utf8<b.name_utf8;
                    });
                }
            } catch (const Error& e) {error=wide(e.what());}
              catch (const std::bad_alloc&) {error=L"内存不足，操作失败。";}
              catch (...) {error=L"操作失败，请检查文件和权限。";}
            PostMessageW(win,Done,0,0);
        });
        busy=true;
        controls();
    }
    void finish() {
        if (!busy) return;
        worker.join();
        busy=false;
        if (!error.empty()) {
            if (!unlocked) vault.lock();
            controls();
            status(error,true);
            SetFocus(ctl(unlocked?Search:Password));
            return;
        }
        if (!unlocked) {
            unlocked=true;
            clear_inputs();
            layout();
        }
        if (reload) {
            entries=std::move(result);
            SetWindowTextW(ctl(Search),L"");
            filter();
        }
        controls();
        status(success);
        SetFocus(ctl(unlocked && !visible.empty()?Files:Import));
    }
    void enter() {
        require(!folder.empty(),Errc::invalid_input,"请先选择文件夹。");
        root=folder;
        if (creating) {
            auto name=read_text(ctl(Name));
            require(!name.empty(),Errc::invalid_input,"请输入保险箱名称。");
            safe_name(name,Errc::invalid_input);
            root/=name;
        }
        auto pass=std::make_shared<PasswordData>(ctl(Password));
        if (creating) {
            PasswordData repeat(ctl(Repeat));
            require(repeat.view()==pass->view(),Errc::invalid_input,"两次主密码不一致，请重新输入。");
        }
        start(creating?L"正在创建保险箱…":L"正在验证主密码…",L"已解锁。请选择文件，或导入新文件。",true,
            [this,pass] {
                if (creating) vault.create(root,pass->view());
                else vault.unlock(root,pass->view());
            });
    }
    void action(int id,int notification) {
        if (busy) return;
        if (id==Name || id==Password || id==Repeat || id==Search) {
            if (notification==EN_SETFOCUS || notification==EN_KILLFOCUS) InvalidateRect(win,nullptr,FALSE);
            if (notification==EN_CHANGE && id==Search && unlocked) filter();
            return;
        }
        if (!unlocked) {
            if (id==OpenTab || id==NewTab) {
                if (creating==(id==NewTab)) return;
                creating=id==NewTab;
                folder.clear();
                clear_inputs();
                status(L"");
                layout();
            } else if (id==Browse) {
                auto dir=select_folder(creating,win);
                if (!dir) return;
                folder=*dir;
                status(L"");
                InvalidateRect(win,nullptr,FALSE);
                SetFocus(ctl(creating?Name:Password));
            } else if (id==Submit) enter();
            return;
        }
        if (id==Lock) {lock();return;}
        if (id==Files) {
            if (notification==LBN_SELCHANGE) controls();
            return;
        }
        if (id==Refresh) start(L"正在刷新…",L"已刷新文件列表。",true,[]{});
        if (id==Import) {
            auto source=select_file({},win);
            if (source) start(L"正在加密并导入…",L"已导入 "+source->filename().wstring(),true,
                              [this,source]{vault.import_file(*source);});
        }
        int index=selection();
        if(index<0) return;
        auto entry=entries[index];
        auto name=wide(entry.name_utf8);
        if (id==Export) {
            auto target=select_file(name,win);
            if (target) start(L"正在验证并导出…",L"已导出明文到 "+target->wstring(),false,
                               [this,target,entry]{vault.export_file(entry.id,*target);});
        } else if (id==Remove) {
            auto question=L"确定从保险箱删除以下文件？\n\n"+name+L"\n"+number(entry.size)+
                L" 字节\n\n此操作无法撤销。";
            if (MessageBoxW(win,question.c_str(),L"确认删除",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES)
                start(L"正在删除…",L"已删除 "+name,true,[this,entry]{vault.erase(entry.id,true);});
        }
    }
    LRESULT handle(UINT msg,WPARAM wp,LPARAM lp) {
        switch(msg) {
        case WM_CREATE: setup(); return 0;
        case WM_COMMAND: action(LOWORD(wp),HIWORD(wp)); return 0;
        case WM_DRAWITEM: draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;
        case WM_MEASUREITEM: reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=p(50);return TRUE;
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc=BeginPaint(win,&ps);
            HDC buffer=CreateCompatibleDC(dc);
            auto bmp=CreateCompatibleBitmap(dc,p(W),p(H));
            auto old=SelectObject(buffer,bmp);
            paint({buffer,scale});
            BitBlt(dc,0,0,p(W),p(H),buffer,0,0,SRCCOPY);
            SelectObject(buffer,old);
            DeleteObject(bmp);
            DeleteDC(buffer);
            EndPaint(win,&ps);
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            auto dc=HDC(wp);
            SetBkColor(dc,rgb(white));
            SetTextColor(dc,rgb(HWND(lp)==ctl(Status)?(failed?0xBA3543:teal):ink));
            return LRESULT(background);
        }
        case Done: finish();return 0;
        case WM_CLOSE:
            if (busy) {status(L"正在处理文件，请等操作完成后关闭。");return 0;}
            clear_inputs();
            vault.lock();
            DestroyWindow(win);
            return 0;
        case WM_DESTROY: PostQuitMessage(0);return 0;
        }
        return DefWindowProcW(win,msg,wp,lp);
    }
public:
    explicit Window(double s):scale(s),normal(font(15,s)) {}
    ~Window() {
        if(worker.joinable()) worker.join();
        DeleteObject(normal);
        DeleteObject(background);
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<Window*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            self=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->win=w;
            SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(self));
        }
        if (!self) return DefWindowProcW(w,msg,wp,lp);
        try {return self->handle(msg,wp,lp);}
        catch (const Error& e) {
            if (msg==WM_CREATE) return -1;
            if (msg==WM_COMMAND && LOWORD(wp)==Submit) {
                SetWindowTextW(self->ctl(Password),L"");
                SetWindowTextW(self->ctl(Repeat),L"");
            }
            self->status(wide(e.what()),true);
        } catch (...) {
            if (msg==WM_CREATE) return -1;
            self->status(L"操作失败，请检查路径或系统资源。",true);
        }
        return 0;
    }
};

int run(HINSTANCE instance) {
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    double scale=std::min({GetDpiForSystem()/96.0,(area.right-area.left-30)/double(W),
                           (area.bottom-area.top-70)/double(H)});
    Window app(scale);
    WNDCLASSW wc{};
    wc.hInstance=instance;
    wc.lpfnWndProc=Window::proc;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=L"SecureVaultDesktop";
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    DWORD style=WS_OVERLAPPED|WS_SYSMENU|WS_CAPTION|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT r{0,0,px(W,scale),px(H,scale)};
    AdjustWindowRect(&r,style,FALSE);
    int width=r.right-r.left,height=r.bottom-r.top;
    HWND window=CreateWindowW(wc.lpszClassName,L"SecureVault  ·  文件保险箱",style,
        (area.left+area.right-width)/2,(area.top+area.bottom-height)/2,width,height,
        nullptr,nullptr,instance,&app);
    if (!window) throw Error(Errc::io,"创建窗口失败");
    ShowWindow(window,SW_SHOW);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN &&
           (msg.hwnd==GetDlgItem(window,Password) || msg.hwnd==GetDlgItem(window,Repeat))) {
            SendMessageW(window,WM_COMMAND,Submit,0);
            continue;
        }
        if(!IsDialogMessageW(window,&msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return 0;
}
}


