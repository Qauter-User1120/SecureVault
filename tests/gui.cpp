#include "window_driver.hpp"
#include "../src/gui.hpp"
#include <fstream>
#include <objidl.h>
#include <gdiplus.h>
using namespace ui;
using namespace sv::detail;
namespace {
template<class Test> void wait_for(Test test,const char* msg) {
    for (int i=0;i<300;++i) {
        if(test()) return;
        Sleep(40);
    }
    throw std::runtime_error(msg);
}
HWND find_window(DWORD pid,const wchar_t* title) {
    Dialog d{pid,title};
    wait_for([&]{EnumWindows(Dialog::find,reinterpret_cast<LPARAM>(&d));return d.window!=nullptr;},"window timeout");
    return d.window;
}
// 仅截取本测试创建的应用窗口。调用点均无密码输入。
void capture(HWND window,const fs::path& file) {
    Sleep(180);
    RECT r{};
    GetClientRect(window,&r);
    HDC dc=GetDC(window);
    HDC memory=CreateCompatibleDC(dc);
    auto bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto prev=SelectObject(memory,bmp);
    PrintWindow(window,memory,PW_CLIENTONLY|2);
    SelectObject(memory,prev);
    CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    Gdiplus::Bitmap(bmp,nullptr).Save(file.c_str(),&png);
    DeleteObject(bmp);
    DeleteDC(memory);
    ReleaseDC(window,dc);
}
}
int wmain(int argc,wchar_t** argv) try {
    check(argc==2 && sodium_init()>=0,"test startup");
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    Gdiplus::GdiplusStartup(&token,&input,nullptr);
    Id id;
    randombytes_buf(id.data(),id.size());
    auto dir=fs::absolute("gui-"+hex(id.data()));
    check(fs::create_directory(dir),"fresh directory");
    auto source=dir/L"课程 设计.txt";
    std::ofstream(source)<<"GUI test";
    auto box=dir/L"个人资料";
    randombytes_buf(id.data(),id.size());
    auto pass=L" "+fs::path(hex(id.data())).wstring()+L" ";
    Child child;
    STARTUPINFOW startup{};
    startup.cb=sizeof startup;
    check(CreateProcessW(argv[1],nullptr,nullptr,nullptr,FALSE,0,nullptr,dir.c_str(),&startup,&child.proc),"launch");
    auto pid=child.proc.dwProcessId;
    auto window=find_window(pid,L"SecureVault  ·  文件保险箱");
    auto ctl=[&](int n){return GetDlgItem(window,n);};
    auto enabled=[&](int n){return IsWindowEnabled(ctl(n)) && IsWindowVisible(ctl(n));};
    auto click=[&](int n){
        wait_for([&]{return enabled(n) && IsWindowEnabled(window);},"button disabled");
        check(PostMessageW(ctl(n),BM_CLICK,0,0)!=0,"click");
    };
    auto type=[&](int n,const std::wstring& text){
        wait_for([&]{return enabled(n) && IsWindowEnabled(window);},"edit disabled");
        check(SendMessageW(ctl(n),WM_SETTEXT,0,LPARAM(text.c_str()))!=0,"text");
    };
    auto status=[&](const wchar_t* part){
        wait_for([&]{
            wchar_t s[512]{};
            SendMessageW(ctl(ui::Status),WM_GETTEXT,512,LPARAM(s));
            return wcsstr(s,part)!=nullptr;
        },"status timeout");
    };
    auto choose=[&](int n,const wchar_t* title,const fs::path& path){
        click(n);
        Dialog d{pid,title};
        d.wait();
        d.close(path);
    };
    auto row=[&]{
        check(SendMessageW(ctl(Files),LB_SETCURSEL,0,0)==0,"select");
        SendMessageW(window,WM_COMMAND,MAKEWPARAM(Files,LBN_SELCHANGE),LPARAM(ctl(Files)));
    };
    auto count=[&]{return SendMessageW(ctl(Files),LB_GETCOUNT,0,0);};
    capture(window,dir/"home.png");
    click(NewTab);
    wait_for([&]{return enabled(Repeat);},"new page");
    capture(window,dir/"new.png");
    check((GetWindowLongW(ctl(Password),GWL_STYLE)&ES_PASSWORD)!=0,"password visible");
    choose(Browse,L"选择新保险箱的存放位置",dir);
    type(Name,box.filename().wstring());
    type(Password,pass);
    type(Repeat,pass+L"x");
    click(Submit);
    status(L"不一致");
    check(!fs::exists(box),"created with mismatched password");
    type(Password,pass);
    type(Repeat,pass);
    click(Submit);
    status(L"已解锁");
    check(!enabled(Remove) && !enabled(Export),"empty actions");
    capture(window,dir/"empty.png");
    choose(Import,L"选择要导入的文件",{});
    check(count()==0 && fs::is_empty(box/"objects"),"cancel import");
    choose(Import,L"选择要导入的文件",source);
    status(L"已导入");
    check(count()==1,"import");
    type(Search,L"none");
    check(count()==0,"filter");
    type(Search,L"课程");
    check(count()==1,"search");
    type(Search,L"");
    row();
    capture(window,dir/"files.png");
    auto existing=dir/L"保留.txt";
    std::ofstream(existing)<<"keep";
    choose(Export,L"导出明文文件",existing);
    status(L"目标已存在");
    std::string kept;
    std::ifstream(existing)>>kept;
    check(kept=="keep","existing target changed");
    auto dest=dir/L"导出 文件.txt";
    choose(Export,L"导出明文文件",dest);
    status(L"已导出");
    std::string lineText;
    std::getline(std::ifstream(dest),lineText);
    check(lineText=="GUI test","round trip");
    click(Lock);
    status(L"已锁定");
    check(count()==0 && !enabled(Import),"locked");
    choose(Browse,L"打开已有保险箱",box);
    type(Password,pass+L"x");
    click(Submit);
    status(L"主密码错误");
    check(!enabled(Import),"bad password");
    type(Password,pass);
    click(Submit);
    status(L"已解锁");
    click(Refresh);
    status(L"已刷新");
    row();
    for (int answer : {IDNO,IDYES}) {
        click(Remove);
        auto question=find_window(pid,L"确认删除");
        PostMessageW(GetDlgItem(question,answer),BM_CLICK,0,0);
        wait_for([&]{return !IsWindow(question);},"confirmation");
        if(answer==IDNO) check(count()==1 && !fs::is_empty(box/"objects"),"cancel");
    }
    status(L"已删除");
    check(count()==0 && fs::is_empty(box/"objects"),"delete");
    PostMessageW(window,WM_CLOSE,0,0);
    check(WaitForSingleObject(child.proc.hProcess,5000)==WAIT_OBJECT_0,"close");
    Gdiplus::GdiplusShutdown(token);
    std::cout<<"PASS: GUI create, password, search, import, export, lock, reopen, refresh, cancel, delete and close\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"GUI failed: "<<e.what()<<'\n';
    return 1;
}
