// 单独的测试翻译单元，直接复用正式窗口及对话框，不安装显示驱动或改桌面分辨率。
#include "../src/gui.cpp"
#include <fstream>
#include <iostream>
#include <sstream>
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace ui {
static void ensure(bool ok,const std::string& reason) {
    if(!ok)throw std::runtime_error(reason);
}
static RECT bounds(HWND h) {
    RECT r{};
    GetClientRect(h,&r);
    return r;
}
static int verify(HWND h,const std::string& page) {
    auto client=bounds(h);
    std::vector<std::pair<int,RECT>> boxes;
    for(auto child=GetWindow(h,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        if(!(GetWindowLongW(child,GWL_STYLE)&WS_VISIBLE))continue;
        int id=GetDlgCtrlID(child);
        RECT r{};
        GetWindowRect(child,&r);
        MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&r),2);
        auto where=page+" id "+std::to_string(id);
        ensure(r.left>=0 && r.top>=0 && r.right<=client.right && r.bottom<=client.bottom &&
               r.right>r.left && r.bottom>r.top,where+" outside client");
        for(auto& prev:boxes) {
            RECT shared{};
            ensure(!IntersectRect(&shared,&r,&prev.second),where+" overlaps "+std::to_string(prev.first));
        }
        boxes.emplace_back(id,r);
        wchar_t name[64]{};
        GetClassNameW(child,name,64);
        if(!lstrcmpiW(name,L"Button") || !lstrcmpiW(name,L"Static")) {
            if(id==Theme || id==Paths || id==ui::Status) continue;
            auto txt=read_text(child);
            if(txt.empty())continue;
            auto dc=GetDC(child);
            auto f=HFONT(SendMessageW(child,WM_GETFONT,0,0));
            auto old=SelectObject(dc,f);
            SIZE size{};
            GetTextExtentPoint32W(dc,txt.c_str(),int(txt.size()),&size);
            SelectObject(dc,old);
            ReleaseDC(child,dc);
            ensure(size.cx<=r.right-r.left && size.cy<=r.bottom-r.top,where+" text does not fit");
        }
    }
    return int(boxes.size());
}
static void render(HWND h,const fs::path& path) {
    SetWindowPos(h,nullptr,-18000,-18000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);

    auto r=bounds(h);
    auto dc=GetDC(h);
    auto buffer=CreateCompatibleDC(dc);
    auto bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto prev=SelectObject(buffer,bmp);
    // WM_PRINT 按整窗坐标绘制子控件，位图只保留客户区。
    RECT outer{};
    GetWindowRect(h,&outer);
    POINT origin{};
    ClientToScreen(h,&origin);
    SetViewportOrgEx(buffer,outer.left-origin.x,outer.top-origin.y,nullptr);
    SendMessageW(h,WM_PRINT,WPARAM(buffer),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
    SetViewportOrgEx(buffer,0,0,nullptr);
    GdiFlush();
    auto base=GetPixel(buffer,0,0);
    bool painted=false;
    for(int y=5;y<r.bottom && !painted;y+=13)
        for(int x=5;x<r.right;x+=13)
            if(GetPixel(buffer,x,y)!=base){painted=true;break;}
    ensure(painted,"blank render");
    SelectObject(buffer,prev);
    if(!path.empty()){
        CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
        ensure(Bitmap(bmp,nullptr).Save(path.c_str(),&png)==Ok,"save failed");
    }
    DeleteObject(bmp);
    DeleteDC(buffer);
    ReleaseDC(h,dc);
}
struct LayoutProbe {
    Display screen;
    fs::path evidence;
    int checks=0,pages=0;
    fs::path output(const std::string& name) const {
        return evidence.empty()?fs::path{}:evidence/(name+".png");
    }
    void page(HWND h,const std::string& name) {
        int n=verify(h,name);
        ensure(n>=2,"no active controls "+name);
        checks+=n;
        ++pages;
        try {render(h,output(name));} catch(...){std::cerr<<name<<" ";throw;}
    }
    void dialogs(HWND owner) {
        for(int i:{2,3,4,5}){
            auto proc=[](HWND h,UINT msg,WPARAM wp,LPARAM lp)->INT_PTR {
                if(msg==WM_INITDIALOG){
                    auto& screen=*reinterpret_cast<Display*>(lp);
                    size_modal(h,screen);
                    if(GetDlgItem(h,30)){
                        bool remove=GetDlgItem(h,IDYES)!=nullptr;
                        Notice notice{L"SecureVault",remove?L"删除后无法撤销。原始文件将保留。":L"检查结果",
                                      L"文件夹 / 文件名.txt",remove};
                        return Notice::proc(h,msg,wp,LPARAM(&notice));
                    }
                    modal_style(h,msg,wp,lp);
                    return TRUE;
                }
                if(msg==WM_PRINTCLIENT && GetDlgItem(h,11)){
                    // 自绘背景使用客户区坐标，子控件由系统按整窗坐标输出。
                    auto dc=HDC(wp);
                    auto state=SaveDC(dc);
                    SetViewportOrgEx(dc,0,0,nullptr);
                    auto result=modal_style(h,msg,wp,lp);
                    RestoreDC(dc,state);
                    return result;
                }
                return modal_style(h,msg,wp,lp);
            };
            auto h=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(i),owner,proc,LPARAM(&screen));
            ensure(h!=nullptr,"dialog creation");
            auto r=bounds(h);
            RECT framed=r;
            AdjustWindowRectExForDpi(&framed,DWORD(GetWindowLongW(h,GWL_STYLE)),FALSE,
                                     DWORD(GetWindowLongW(h,GWL_EXSTYLE)),screen.dpi);
            ensure(framed.right-framed.left<=screen.work.right && framed.bottom-framed.top<=screen.work.bottom,
                   "modal exceeds work area");
            page(h,"modal-"+std::to_string(i));
            DestroyWindow(h);
        }
    }
    void run(const Layout& size,bool night) {
        ensure(size.width<=screen.work.right && size.height<=screen.work.bottom,"window exceeds work area");
        Window app(size.scale);
        app.dark=night;
        auto h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"SVLayoutProbe",L"layout",WS_POPUP|WS_CLIPCHILDREN,
            -18000,-18000,px(W,size.scale),px(H,size.scale),nullptr,nullptr,GetModuleHandleW(nullptr),&app);
        ensure(h!=nullptr,"main creation");
        page(h,"open");
        app.creating=true;
        app.layout();
        app.status(L"主密码不能为空",true);
        page(h,"create");
        app.unlocked=true;
        app.root=L"示例保险箱";
        app.layout();
        app.filter();
        app.status(L"已解锁。");
        page(h,"empty");
        for(int j=0;j<16;++j)
            app.entries.push_back({std::to_string(j),u8"计算机课程设计个人资料与长名称示例文件"+std::to_string(j)+".pdf",4294967297ULL,u8"课程/第一学期/实验"});
        app.totals[0]=app.entries.size();
        for(const auto& entry:app.entries){
            app.totalBytes+=entry.size;
            ++app.totals[category_of(wide(entry.name_utf8))];
        }
        app.filter();
        auto list=app.ctl(Files);
        SendMessageW(list,LB_SETSEL,TRUE,0);
        app.controls();
        ensure(IsWindowEnabled(app.ctl(Export)) && IsWindowEnabled(app.ctl(Rename)),"selection state");
        page(h,"files");
        app.busy=app.canStop=true;
        app.percent=48;
        app.controls();
        ensure(GetWindowLongW(app.ctl(Cancel),GWL_STYLE)&WS_VISIBLE,"missing cancel");
        page(h,"progress");
        app.busy=false;
        app.controls();
        SetWindowTextW(app.ctl(Search),L"xyz");
        ensure(app.visible.empty(),"filter");
        page(h,"search");
        dialogs(h);
        DestroyWindow(h);
        MSG m{};
        while(PeekMessageW(&m,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE)){}
    }
};
}
int wmain(int argc,wchar_t** argv) try {
    using namespace ui;
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES|ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
    GdiplusStartupInput input;
    ULONG_PTR token{};
    GdiplusStartup(&token,&input,nullptr);
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=Window::proc;
    wc.lpszClassName=L"SVLayoutProbe";
    ensure(RegisterClassW(&wc)!=0,"register");
    prefKey=L"Software\\SecureVaultLayoutTests";
    auto dir=fs::absolute("layout-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    ensure(fs::create_directory(dir),"output");
    std::ofstream csv(dir/"matrix.csv");
    csv<<"screen,dpi,work_height,scale,width,height,pages,controls\n";
    const SIZE sizes[]={{1024,600},{1024,768},{1280,720},{1280,800},{1366,768},{1440,900},{1536,864},
                        {1600,900},{1920,1080},{1920,1200},{2560,1440},{3440,1440},{3840,2160},{1080,1920}};
    int cases=0,pages=0,checks=0;
    for(auto sz:sizes) for(unsigned dpi:{96,120,144,168,192,216,240,288}) {
        auto id=std::to_string(sz.cx)+"x"+std::to_string(sz.cy)+"-"+std::to_string(dpi*100/96);
        if(argc==2 && !lstrcmpW(argv[1],L"--preview") && id!="1024x600-150")continue;
        Display target{{0,0,sz.cx,sz.cy-MulDiv(48,dpi,96)},dpi};
        auto size=fit(target,W,H,mainStyle);
        LayoutProbe probe{target,{}};
        for(bool dark:{false,true}){
            if(id=="1024x600-150" || id=="1366x768-125" || id=="1920x1080-150" ||
               id=="2560x1440-100" || id=="3840x2160-200"){
                probe.evidence=dir/(id+(dark?"-dark":"-light"));
                fs::create_directory(probe.evidence);
            }
            try {probe.run(size,dark);} catch(...){std::cerr<<id<<" ";throw;}
        }
        ++cases;pages+=probe.pages;checks+=probe.checks;
        csv<<sz.cx<<"x"<<sz.cy<<","<<dpi<<","<<target.work.bottom<<","<<size.scale<<","
           <<size.width<<","<<size.height<<","<<probe.pages<<","<<probe.checks<<std::endl;
    }
    GdiplusShutdown(token);
    std::cout<<"PASS "<<cases<<" profiles "<<pages<<" views "<<checks<<" controls "<<dir.filename().string()<<"\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<std::endl;return 1;}
