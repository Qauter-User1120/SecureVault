#include "internal.hpp"
#include "gui.hpp"
#include "layout.hpp"
#include "painting.hpp"
#include "file_dialog.hpp"
#include <commctrl.h>
#include <dwmapi.h>
#include <thread>
#include <functional>
#include <utility>
#include <shellapi.h>
#include <atomic>
#include <set>

namespace ui {
using namespace sv;
using namespace sv::detail;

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

#include "dialog_skin.hpp"
#include "desktop.hpp"
class Window {
    friend struct LayoutProbe;
    bool dark=preference(L"Dark",0)!=0;
    DWORD idle=preference(L"Idle",10);
    ULONGLONG last=GetTickCount64();
    std::atomic<bool> stopping{false};
    std::atomic<int> percent{0};
    bool canStop=false,diagnose=false;
    int order=0,category=0;
    std::array<size_t,6> totals{};
    uint64_t totalBytes=0;
    HBRUSH pageBrush=nullptr;
    std::string directory;
    std::vector<std::string> issues;
    std::size_t completedCount=0;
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
        MoveWindow(ctl(id),p(x),p(y),p(x+w)-p(x),p(y+h)-p(y),TRUE);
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
    static LRESULT CALLBACK edit_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR cue) {
        auto result=DefSubclassProc(h,msg,wp,lp);
        if ((msg==WM_PAINT || msg==WM_PRINTCLIENT) && GetWindowTextLengthW(h)==0 && GetFocus()!=h) {
            auto dc=msg==WM_PRINTCLIENT?HDC(wp):GetDC(h);
            RECT r{};
            GetClientRect(h,&r);
            auto f=SelectObject(dc,HFONT(SendMessageW(h,WM_GETFONT,0,0)));
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,rgb(muted));
            DrawTextW(dc,LPCWSTR(cue),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
            SelectObject(dc,f);
            if(msg==WM_PAINT) ReleaseDC(h,dc);
        }
        if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS) InvalidateRect(h,nullptr,TRUE);
        return result;
    }
    void edit(int id,LPCWSTR cue,bool secret=false) {
        add(id,L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|(secret?ES_PASSWORD:0));
        SendMessageW(ctl(id),EM_SETLIMITTEXT,secret?4095:255,0);
        SetWindowSubclass(ctl(id),edit_proc,1,DWORD_PTR(cue));
    }
    void setup() {
        button(OpenTab,L"打开保险箱",512,79,216,40);
        button(NewTab,L"新建保险箱",730,79,216,40);
        button(Browse,L"选择位置",833,0,114,48);
        edit(Name,L"例如：我的资料");
        edit(Password,L"请输入主密码",true);
        edit(Repeat,L"再次输入主密码",true);
        button(Submit,L"解锁保险箱",511,0,436,50);
        edit(Search,L"搜索文件名");
        place(Search,293,121,261,24);
        button(Import,L"导入文件",864,31,144,46);
        button(Export,L"导出",808,189,89,36);
        button(Remove,L"删除",907,189,89,36);
        button(Refresh,L"刷新",918,111,90,44);
        button(Lock,L"锁定保险箱",16,607,190,46);
        add(Files,L"LISTBOX",L"",WS_TABSTOP|WS_VSCROLL|LBS_EXTENDEDSEL|LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT);
        place(Files,255,275,752,337);
        SendMessageW(ctl(Files),LB_SETITEMHEIGHT,0,p(56));
        add(Status,L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS|SS_NOPREFIX);
        button(Tools,L"工具与设置",16,550,190,43);
        button(Paths,L"全部目录",585,111,183,44);
        button(Category,L"全部文件",16,132,190,43);
        const wchar_t* labels[]={L"图片",L"文档",L"影音",L"压缩包",L"其他"};
        for(int i=0;i<5;++i) button(Images+i,labels[i],16,179+i*47,190,43);
        button(Verify,L"完整性检查",16,453,190,43);
        button(Backup,L"加密备份",16,500,190,43);
        button(Theme,L"切换主题",0,0,44,44);
        button(Rename,L"重命名",688,189,110,36);
        button(Sort,L"名称 ↑",779,111,128,44);
        button(Cancel,L"取消",925,628,82,36);
        add(Meter,PROGRESS_CLASSW,L"",PBS_SMOOTH);
        place(Meter,660,640,190,12);
        SetTimer(win,1,150,nullptr);
        DragAcceptFiles(win,TRUE);
        theme();
        vault.progress=[this](uint64_t done,uint64_t total){
            if (stopping) throw Error(Errc::cancelled,"已取消，已完成的文件保留");
            percent=total?int(100.0*done/total):100;
        };
        layout();
    }
    void status(const wstring& message,bool bad=false) {
        failed=bad;
        SetWindowTextW(ctl(Status),message.c_str());
        InvalidateRect(ctl(Status),nullptr,TRUE);
        InvalidateRect(win,nullptr,FALSE);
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
        for (int id=Tools;id<=Category;++id) ShowWindow(ctl(id),unlocked?SW_SHOW:SW_HIDE);
        for (int i=Images;i<=Rename;++i) ShowWindow(ctl(i),unlocked||i==Theme?SW_SHOW:SW_HIDE);
        place(Theme,unlocked?806:966,unlocked?32:20,44,44);
        place(Browse,833,creating?207:279,114,48);
        place(Name,551,304,380,24);
        place(Password,551,creating?389:396,380,24);
        place(Repeat,551,474,380,24);
        place(Submit,511,creating?535:470,436,50);
        place(Status,unlocked?276:511,unlocked?636:626,unlocked?728:436,40);
        SetWindowTextW(ctl(Submit),creating?L"创建并解锁":L"解锁保险箱");
        InvalidateRect(win,nullptr,TRUE);
        for(int i=OpenTab;i<=Status;++i) InvalidateRect(ctl(i),nullptr,TRUE);
        SetFocus(ctl(unlocked?Search:Browse));
    }
#include "views.hpp"
    std::vector<Entry> selection() const {
        std::vector<Entry> chosen;
        for(size_t row=0;row<visible.size();++row)
            if(SendMessageW(ctl(Files),LB_GETSEL,row,0)>0) chosen.push_back(entries[visible[row]]);
        return chosen;
    }
    void controls() {
        auto count=SendMessageW(ctl(Files),LB_GETSELCOUNT,0,0);
        for(int i=OpenTab;i<=Rename;++i) {
            if (i!=Status && i!=Cancel && i!=Meter)
                EnableWindow(ctl(i),!busy && ((i!=Export && i!=Remove) || count>0) && (i!=Rename || count==1));
        }
        bool progress=busy && canStop;
        ShowWindow(ctl(Cancel),progress?SW_SHOW:SW_HIDE);
        ShowWindow(ctl(Meter),progress?SW_SHOW:SW_HIDE);
        if (unlocked) place(Status,280,636,progress?365:725,40);
        InvalidateRect(win,nullptr,FALSE);
    }
    void filter() {
        HWND list=ctl(Files);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        visible.clear();
        auto query=read_text(ctl(Search));
        std::sort(entries.begin(),entries.end(),[this](const auto& a,const auto& b){
            if (order>=2 && a.size!=b.size) return order==2?a.size<b.size:a.size>b.size;
            return order==1?a.name_utf8>b.name_utf8:a.name_utf8<b.name_utf8;
        });
        for (size_t i=0;i<entries.size();++i) {
            auto s=wide(entries[i].name_utf8);
            if (category && category_of(s)!=category) continue;
            if (!directory.empty() && entries[i].folder!=directory &&
                entries[i].folder.rfind(directory+"/",0)!=0) continue;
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
        totals={};totalBytes=0;
        result.clear();
        root.clear();
        folder.clear();
        success.clear();
        error.clear();
        unlocked=creating=false;
        directory.clear();
        issues.clear();
        category=0;
        SetWindowTextW(ctl(Paths),L"全部目录");
        SetWindowTextW(ctl(Category),L"全部文件");
        clear_inputs();
        filter();
        layout();
        status(L"已锁定，请重新选择保险箱。");
    }
    // 每次只执行一个任务。工作线程不访问界面控件，防止锁定或关闭与文件写入并发。
    void start(const wstring& message,const wstring& completed,bool refresh,std::function<void()> action,
               bool cancellable=false,bool deep=false) {
        error.clear();
        result.clear();
        success=completed;
        reload=refresh;
        canStop=cancellable;
        diagnose=deep;
        percent=0;
        stopping=false;
        completedCount=0;
        SendMessageW(ctl(Meter),PBM_SETPOS,0,0);
        status(message);
        worker=std::thread([this,task=std::move(action)]() mutable {
            try {
                try { task(); }
                catch(const Error& e) { error=wide(e.what()); }
                task=nullptr;
                if (reload && vault.is_unlocked()) {
                    result=vault.scan(issues,diagnose && error.empty());
                } else reload=false;
            } catch (const Error& e) {reload=false;error=wide(e.what());}
              catch (...) {reload=false;error=L"操作失败，请检查文件和权限。";}
            PostMessageW(win,Done,0,0);
        });
        busy=true;
        controls();
    }
    void finish() {
        if (!busy) return;
        worker.join();
        busy=false;
        controls();
        if (unlocked && !vault.is_unlocked()) {
            auto message=error.empty()?success:error;
            bool bad=!error.empty();
            lock();
            status(message,bad);
            return;
        }
        if (!unlocked && !error.empty()) {
            vault.lock();
            status(error,true);
            SetFocus(ctl(Password));
            return;
        }
        if (!unlocked) {
            unlocked=true;
            activity();
            clear_inputs();
            layout();
        }
        if (reload) {
            entries=std::move(result);
            totals={};totals[0]=entries.size();totalBytes=0;
            for(auto& e:entries) {totalBytes+=e.size;++totals[category_of(wide(e.name_utf8))];}
            for(int i=Images;i<=Other;++i) InvalidateRect(ctl(i),nullptr,TRUE);
            InvalidateRect(ctl(Category),nullptr,TRUE);
            SetWindowTextW(ctl(Search),L"");
            filter();
        }
        controls();
        if (!error.empty()) status(error+L"  ·  已完成 "+number(completedCount)+L" 项",true);
        else if (reload && !issues.empty()) {
            status(L"发现 "+number(issues.size())+L" 个异常项，已跳过。可导出正常文件，详情见工具与设置。",true);
            if (diagnose) show_issues();
        } else status(success);
        SetFocus(ctl(!visible.empty()?Files:Import));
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
        start(creating?L"正在创建保险箱…":L"正在验证主密码…",L"已解锁。可拖入文件，按 Ctrl 或 Shift 多选。",true,
            [this,pass] {
                if (creating) vault.create(root,pass->view());
                else vault.unlock(root,pass->view());
            });
    }
    bool inMenu=false;
#include "actions.hpp"
    void action(int id,int notification) {
        if (inMenu) return;
        if (id==Cancel && busy && canStop) {stopping=true;status(L"正在取消…");return;}
        if (busy) return;
        if (notification!=EN_SETFOCUS && notification!=EN_KILLFOCUS &&
            notification!=LBN_SETFOCUS && notification!=LBN_KILLFOCUS) activity();
        if (id==Theme) {menu(Theme,7);return;}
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
            if (notification==LBN_DBLCLK) {
                auto items=selection();
                if(items.size()==1) {
                    const auto& e=items.front();
                    Notice{L"文件详情",L"保险箱内的文件",
                        wide(e.name_utf8)+L"\n\n目录    "+(e.folder.empty()?L"根目录":wide(e.folder))+
                        L"\n大小    "+readable(e.size)+L"（"+number(e.size)+L" 字节）",false}.show(win);
                }
            }
            return;
        }
        if (id==Refresh) start(L"正在刷新…",L"已刷新文件列表。",true,[]{});
        if (id==Import) { import_batch(select_many(win));return; }
        if(id==Category || (id>=Images && id<=Other)) {
            category=id==Category?0:id-Images+1;
            filter();
            InvalidateRect(ctl(Category),nullptr,TRUE);
            for(int i=Images;i<=Other;++i) InvalidateRect(ctl(i),nullptr,TRUE);
            return;
        }
        if(id==Verify || id==Backup || id==Rename) {menu(Tools,id==Verify?2:id==Backup?4:1);return;}
        if (id==Tools || id==Paths || id==Sort) { menu(id);return; }
        if (id!=Export && id!=Remove) return;
        auto chosen=selection();
        if(chosen.empty()) return;
        if (id==Export) {
            bool many=chosen.size()>1;
            auto target=many?pick_directory(win,L"选择导出目录（按文件名保存，遇重名停止）"):
                             select_file(wide(chosen.front().name_utf8),win);
            if (target) start(L"正在验证并导出…",L"已导出 "+number(chosen.size())+L" 个明文文件",false,
                [this,target,chosen,many]{
                    for(auto& e:chosen) {
                        vault.export_file(e.id,many?*target/fs::u8path(e.name_utf8):*target);
                        ++completedCount;
                    }
                },true);
        } else {
            wstring question=L"确定从保险箱删除 "+number(chosen.size())+L" 个文件？\n";
            for(const auto& e:chosen)
                question+=L"\n"+wide(e.folder.empty()?e.name_utf8:e.folder+"/"+e.name_utf8);
            question+=L"\n\n此操作无法撤销。";
            if (Notice{L"确认删除",L"仅删除保险箱内的副本，原始文件会保留。",question,true}.show(win))
                start(L"正在删除…",L"已删除 "+number(chosen.size())+L" 个文件",true,[this,chosen]{
                    for(auto& e:chosen) {vault.erase(e.id,true);++completedCount;}
                });
        }
    }
    LRESULT handle(UINT msg,WPARAM wp,LPARAM lp) {
        switch(msg) {
        case WM_KEYDOWN:
            if (wp==VK_F2 && unlocked && !busy && IsWindowEnabled(win)) {menu(Tools,1);return 0;}
            break;
        case WM_DROPFILES: drop(reinterpret_cast<HDROP>(wp));return 0;
        case WM_TIMER:
            if (busy && canStop) {
                SendMessageW(ctl(Meter),PBM_SETPOS,percent.load(),0);
                RECT area{p(850),p(627),p(919),p(665)};
                InvalidateRect(win,&area,FALSE);
            }
            if (!busy && unlocked && idle && !inMenu && IsWindowEnabled(win) &&
                GetTickCount64()-last>=idle*60000ULL) lock();
            return 0;
        case WM_CREATE: setup(); return 0;
        case WM_COMMAND: action(LOWORD(wp),HIWORD(wp)); return 0;
        case WM_MENUCHAR: return menu_key(wp,HMENU(lp));
        case WM_DRAWITEM: {
            auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if(d.CtlType==ODT_MENU) return draw_menu(d);
            draw(d);return TRUE;
        }
        case WM_MEASUREITEM: {
            auto& d=*reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if(d.CtlType==ODT_MENU) {
                d.itemWidth=p(d.itemID>=10 && d.itemID<30?132:244);
                d.itemHeight=p(34);
            } else d.itemHeight=p(56);
            return TRUE;
        }
        case WM_ERASEBKGND: return TRUE;
        case WM_PRINTCLIENT:
            paint({HDC(wp),scale});
            return 0;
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
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            auto dc=HDC(wp);
            bool note=HWND(lp)==ctl(Status);
            SetBkColor(dc,rgb(note?surface:white));
            SetTextColor(dc,rgb(note?(failed?danger:muted):ink));
            return LRESULT(note?pageBrush:background);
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
    explicit Window(double s):scale(s),normal(font(15,s)) {
        if (idle!=0 && idle!=1 && idle!=5 && idle!=10 && idle!=30) idle=10;
        theme();
    }
    void theme() {
        palette(dark);
        DeleteObject(background);
        background=CreateSolidBrush(rgb(white));
        if(pageBrush) DeleteObject(pageBrush);
        pageBrush=CreateSolidBrush(rgb(surface));
        if(win) {
            BOOL value=dark;
            DwmSetWindowAttribute(win,20,&value,sizeof(value));
            SetWindowTextW(ctl(Theme),dark?L"切换到浅色模式":L"切换到深色模式");
            RedrawWindow(win,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
        }
    }
    void activity() { last=GetTickCount64(); }
    ~Window() {
        if(worker.joinable()) worker.join();
        DeleteObject(pageBrush);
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

int run(HINSTANCE instance,LPCWSTR settings) {
    prefKey=settings?settings:(low_integrity()?L"Software\\AppDataLow\\Software\\SecureVault\\Desktop2":
                                        L"Software\\SecureVault\\Desktop2");
    auto screen=display_at(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY),GetDpiForSystem());
    auto size=fit(screen,W,H,mainStyle);
    auto origin=centered(screen,size);
    Window app(size.scale);
    WNDCLASSW wc{};
    wc.hInstance=instance;
    wc.lpfnWndProc=Window::proc;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=L"SecureVaultDesktop";
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    HWND window=CreateWindowW(wc.lpszClassName,L"SecureVault 2.1  ·  文件保险箱",mainStyle,
        origin.x,origin.y,size.width,size.height,
        nullptr,nullptr,instance,&app);
    if (!window) throw Error(Errc::io,"创建窗口失败");
    ShowWindow(window,SW_SHOW);
    POINT pointer{};
    GetCursorPos(&pointer);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        // 控件重绘或焦点变化也可能产生鼠标消息。指针未移动时保持原闲置时间。
        if (msg.message==WM_MOUSEMOVE) {
            if (pointer.x!=msg.pt.x || pointer.y!=msg.pt.y) app.activity();
            pointer=msg.pt;
        } else if ((msg.message>=WM_KEYFIRST && msg.message<=WM_KEYLAST) ||
                   (msg.message>=WM_MOUSEFIRST && msg.message<=WM_MOUSELAST)) app.activity();
        if (msg.message==WM_KEYDOWN && IsWindowVisible(GetDlgItem(window,Search)) &&
            IsWindowEnabled(GetDlgItem(window,Search)) && (GetKeyState(VK_CONTROL)&0x8000)) {
            if(msg.wParam=='F'){
                SetFocus(GetDlgItem(window,Search));
                SendDlgItemMessageW(window,Search,EM_SETSEL,0,-1);
                continue;
            }
            if(msg.wParam=='A' && msg.hwnd==GetDlgItem(window,Files)) {
                SendMessageW(msg.hwnd,LB_SETSEL,TRUE,-1);
                SendMessageW(window,WM_COMMAND,MAKEWPARAM(Files,LBN_SELCHANGE),LPARAM(msg.hwnd));
                continue;
            }
        }
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_F2 && msg.hwnd==GetDlgItem(window,Files)) {
            SendMessageW(window,WM_KEYDOWN,VK_F2,0);
            continue;
        }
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
