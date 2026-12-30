#include "gui_support.hpp"
#include <commctrl.h>
#include <shlobj.h>
#include <thread>
#include <atomic>
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using std::wstring;

namespace {
constexpr auto caption=L"SecureVault 2.1  ·  文件保险箱";
const DWORD pid=GetCurrentProcessId();
HWND window{};
HWND ctl(int id){return GetDlgItem(window,id);}
wstring label(HWND w) {
    wchar_t buf[1024]{};
    SendMessageW(w,WM_GETTEXT,1024,LPARAM(buf));
    return buf;
}
void click(HWND w) {
    check(w!=nullptr,"missing control");
    wait_for([&]{return IsWindowVisible(w)&&IsWindowEnabled(w)&&IsWindowEnabled(GetAncestor(w,GA_ROOT));},"button disabled");
    check(PostMessageW(w,BM_CLICK,0,0)!=0,"click");
}
void status(LPCWSTR s) {
    wait_for([&]{return label(ctl(ui::Status)).find(s)!=wstring::npos;},"unexpected status");
}
void edit(HWND h,int id,const wstring& value) {
    check(SendDlgItemMessageW(h,id,WM_SETTEXT,0,LPARAM(value.c_str()))!=0,"set edit");
}
void folder(LPCWSTR title,const fs::path& dir) {
    Dialog d{pid,title};
    d.wait();
    d.close(dir);
}
void open_box(const fs::path& path,const wstring& pass,bool valid=true) {
    click(ctl(Browse));folder(L"打开已有保险箱",path);
    edit(window,Password,pass);click(ctl(Submit));status(valid?L"已解锁":L"主密码错误");
}
void command(int id,int index) {
    std::cerr<<"menu "<<id<<" index "<<index<<std::endl;
    click(ctl(id));
    auto menuActive=[]{
        GUITHREADINFO gi{};
        gi.cbSize=sizeof(gi);
        return GetGUIThreadInfo(GetWindowThreadProcessId(window,nullptr),&gi) && (gi.flags&GUI_POPUPMENUMODE);
    };
    wait_for(menuActive,"menu did not open");
    Sleep(60);
    check(PostMessageW(window,WM_CHAR,'a'+index,1)!=0,"menu accelerator");
    wait_for([&]{return !menuActive();},"menu did not close");
}
void prompt(LPCWSTR title,LPCWSTR value) {
    auto h=find_window(pid,title);
    edit(h,11,value);
    click(GetDlgItem(h,IDOK));
}
void drop(const std::vector<fs::path>& paths) {
    // 与资源管理器投递的宽字符 HDROP 格式相同，所有权交给窗口。
    wstring data;
    for(auto& path:paths){ data+=path.wstring();data.push_back(0); }
    auto bytes=(data.size()+1)*sizeof(wchar_t);
    auto h=GlobalAlloc(GHND,sizeof(DROPFILES)+bytes);
    check(h!=nullptr,"drop handle");
    auto d=static_cast<DROPFILES*>(GlobalLock(h));
    d->pFiles=sizeof(DROPFILES);
    d->fWide=TRUE;
    memcpy(d+1,data.c_str(),bytes);
    GlobalUnlock(h);
    SendMessageW(window,WM_DROPFILES,WPARAM(h),0);
}
int count(){return int(SendMessageW(ctl(Files),LB_GETCOUNT,0,0));}
void select_all(){
    check(SendMessageW(ctl(Files),LB_SETSEL,TRUE,-1)==0,"select all");
    SendMessageW(window,WM_COMMAND,MAKEWPARAM(Files,LBN_SELCHANGE),LPARAM(ctl(Files)));
}
DWORD pref(const wstring& key,LPCWSTR name){
    DWORD result=0,n=sizeof(result);
    if(RegGetValueW(HKEY_CURRENT_USER,key.c_str(),name,RRF_RT_REG_DWORD,nullptr,&result,&n)!=ERROR_SUCCESS) return MAXDWORD;
    return result;
}
void dark_pixel(){
    RECT r{};
    GetClientRect(window,&r);
    auto dc=GetDC(window);
    auto mem=CreateCompatibleDC(dc);
    auto bitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto prev=SelectObject(mem,bitmap);
    PrintWindow(window,mem,PW_CLIENTONLY|2);
    auto c=GetPixel(mem,r.right-12,r.bottom-12);
    SelectObject(mem,prev);DeleteObject(bitmap);DeleteDC(mem);ReleaseDC(window,dc);
    check(c==RGB(20,35,55),"dark palette");
}
void drive(const fs::path& dir,const wstring& prefs,const wstring& pass) {
    auto box=dir/"box";
    auto password=fs::path(pass).u8string();
    {Vault v;v.create(box,password);}
    auto run=[&]{return std::thread([&]{ui::run(GetModuleHandleW(nullptr),prefs.c_str());});};
    auto app=run();
    try {
        window=find_window(pid,caption);
        open_box(box,pass);
        command(Paths,1);
        prompt(L"输入目录，如 资料/项目（导入文件后保留）",L"测试/甲");
        status(L"导入到");
        std::vector<fs::path> paths;
        int n=5;
        for(auto name:{L"照片.PNG",L"a.txt",L"b.mp4",L"c.7z",L"d.bin"}) {
            paths.push_back(dir/name);
            std::ofstream(paths.back())<<std::string(n--,'x');
        }
        drop(paths);status(L"已导入 5");check(count()==5,"drop");
        drop(paths);status(L"同名");check(count()==5,"duplicate drop");
        for(int i=1;i<=5;++i) {
            // 连续分类可能都只有一项。等待本次点击处理完成后再查询结果。
            DWORD_PTR response{};
            check(SendMessageTimeoutW(ctl(Images+i-1),BM_CLICK,0,0,SMTO_ABORTIFHUNG,5000,&response)!=0,
                  "category click");
            const wchar_t* labels[]={L"",L"图片",L"文档",L"影音",L"压缩包",L"其他"};
            wait_for([&]{return label(ctl(Images+i-1))==labels[i] && count()==1;},"category count");
            edit(window,Search,paths[i-1].filename().wstring());
            check(count()==1,"wrong type");
            edit(window,Search,L"");
        }
        click(ctl(Category));wait_for([]{return count()==5;},"all files");
        for(int i=0;i<4;++i) {
            command(Sort,i);
            const wchar_t* titles[]={L"名称 ↑",L"名称 ↓",L"大小 ↑",L"大小 ↓"};
            wait_for([&]{return label(ctl(Sort))==titles[i];},"sort");
            // 列表数据为条目索引，打开重命名框复核第一项。
            SendMessageW(ctl(Files),LB_SETSEL,TRUE,0);
            PostMessageW(ctl(Files),WM_KEYDOWN,VK_F2,0);
            auto h=find_window(pid,L"重命名或移动，如 资料/项目/笔记.txt");
            const wchar_t* names[]={L"a.txt",L"照片.PNG",L"d.bin",L"照片.PNG"};
            check(label(GetDlgItem(h,11))==wstring(L"测试/甲/")+names[i],"actual order");
            click(GetDlgItem(h,IDCANCEL));
            wait_for([&]{return !IsWindow(h);},"dismiss rename");
        }
        command(Paths,2);wait_for([]{return label(ctl(Paths))==L"测试" && count()==5;},"parent path");
        command(Paths,0);wait_for([]{return label(ctl(Paths))==L"全部目录";},"root");
        command(Tools,6);
        Sleep(250);
        status(L"已切换");
        wait_for([&]{return pref(prefs,L"Dark")==1;},"theme");
        Sleep(160);
        dark_pixel();
        capture(window,dir/"dark.png");
        click(ctl(Theme));wait_for([&]{return pref(prefs,L"Dark")==0;},"light");
        command(Tools,6);wait_for([&]{return pref(prefs,L"Dark")==1;},"dark again");
        click(ctl(Verify));status(L"均已通过");
        command(Tools,2);
        auto report=find_window(pid,L"最近一次检查");
        capture(report,dir/"report.png");
        // 信息框通过窗口关闭消息退出，避免依赖系统对确认按钮的编号。
        PostMessageW(report,WM_CLOSE,0,0);
        wait_for([&]{return !IsWindow(report);},"close report");
        click(ctl(Backup));folder(L"选择备份存放位置",dir);
        prompt(L"新保险箱目录名",L"backup");status(L"已验证新副本");
        click(ctl(Lock));status(L"已锁定");
        open_box(dir/"backup",pass);
        command(Tools,4);folder(L"将当前保险箱恢复到新位置",dir);
        prompt(L"新保险箱目录名",L"restore");status(L"已验证新副本");
        click(ctl(Lock));status(L"已锁定");
        open_box(dir/"restore",pass);
        check(count()==5,"restore");
        command(Tools,5);
        auto change=find_window(pid,L"修改主密码");
        capture(change,dir/"password.png");
        for(int i=11;i<=13;++i)
            check(GetWindowLongW(GetDlgItem(change,i),GWL_STYLE)&ES_PASSWORD,"password mask");
        edit(change,11,pass);edit(change,12,pass+L"x");edit(change,13,pass+L"y");
        click(GetDlgItem(change,IDOK));
        PostMessageW(find_window(pid,L"请检查输入"),WM_CLOSE,0,0);
        wait_for([&]{return IsWindowEnabled(change);},"retry");
        edit(change,11,pass);edit(change,12,pass+L"x");edit(change,13,pass+L"x");
        click(GetDlgItem(change,IDOK));status(L"已修改主密码");
        open_box(dir/"restore",pass,false);
        open_box(dir/"restore",pass+L"x");
        select_all();
        click(ctl(Remove));
        auto yes=find_window(pid,L"确认删除");
        capture(yes,dir/"delete.png");
        click(GetDlgItem(yes,IDYES));
        status(L"已删除 5");check(count()==0,"batch delete");
        auto large=dir/"large.bin";
        { std::ofstream f(large,std::ios::binary);f.seekp(512LL*1024*1024);f.put('x'); }
        drop({large});
        wait_for([]{return IsWindowVisible(ctl(Meter)) && SendMessageW(ctl(Meter),PBM_GETPOS,0,0)>0;},"progress");
        click(ctl(Cancel));status(L"已取消");
        check(fs::is_empty(dir/"restore"/"objects"),"cancel cleanup");
        fs::remove(large);
        for (auto pair:{std::pair<int,DWORD>{7,0},{9,5},{10,10},{11,30},{8,1}}) {
            command(Tools,pair.first);
            wait_for([&]{return pref(prefs,L"Idle")==pair.second;},"idle preference");
        }
        PostMessageW(window,WM_CLOSE,0,0);app.join();
        app=run();window=find_window(pid,caption);
        Sleep(160);
        dark_pixel();
        capture(window,dir/"dark-home.png");
        open_box(box,pass);
        ShowWindowAsync(window,SW_MINIMIZE);
        wait_for([]{return IsIconic(window)!=FALSE;},"minimize");
        std::cerr<<"Checking real 60 second idle timeout"<<std::endl;
        auto start=GetTickCount64();
        while ((GetWindowLongW(ctl(Lock),GWL_STYLE)&WS_VISIBLE) && GetTickCount64()-start<68000) Sleep(150);
        check(GetTickCount64()-start>=58500,"early lock");
        status(L"已锁定");
        ShowWindowAsync(window,SW_RESTORE);
        wait_for([]{return !IsIconic(window);},"restore window");
        check(count()==0 && !IsWindowVisible(ctl(Import)),"lock cleanup");
        PostMessageW(window,WM_CLOSE,0,0);app.join();
    } catch (const std::exception& e) {
        std::cerr<<"desktop: "<<e.what()<<std::endl;
        RegDeleteKeyW(HKEY_CURRENT_USER,prefs.c_str());
        std::quick_exit(1);
    }
}
}
int wmain() try {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES|ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    Gdiplus::GdiplusStartup(&token,&input,nullptr);
    check(sodium_init()>=0,"init");
    Id id{};
    randombytes_buf(id.data(),id.size());
    auto tag=fs::path(hex(id.data())).wstring();
    auto dir=fs::absolute(L"desktop-"+tag);
    check(fs::create_directory(dir),"fresh dir");
    auto prefs=(low_integrity()?L"Software\\AppDataLow\\Software\\SecureVaultTest-":
                                L"Software\\SecureVaultTest-")+tag;
    randombytes_buf(id.data(),id.size());
    drive(dir,prefs,fs::path(hex(id.data())).wstring());
    RegDeleteKeyW(HKEY_CURRENT_USER,prefs.c_str());
    Gdiplus::GdiplusShutdown(token);
    std::cout<<"PASS desktop\n";
} catch(const std::exception& e) {std::cerr<<e.what();return 1;}
